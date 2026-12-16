#include "ObjectSoundComponent.h"
#include "ContentScene.h"
#include "Paths.h"
#include <rapidjson/document.h>
#include <fstream>
#include <iterator>

bool ObjectSoundComponent::Load()
{
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/ObjectSounds.json", path)) { return false; }
	std::ifstream file(path);
	if (!file) { return false; }
	const std::string json((std::istreambuf_iterator<char>(file)), {});
	rapidjson::Document document;
	document.Parse(json.c_str());
	if (document.HasParseError() || !document.IsArray()) { return false; }
	std::vector<ObjectSoundRule> candidate;
	for (const auto& row : document.GetArray())
	{
		if (!row.IsObject()) { return false; }
		ObjectSoundRule rule;
		const auto text = [&](const char* key, std::string& output)
		{
			if (!row.HasMember(key) || !row[key].IsString()) { return false; }
			output = row[key].GetString(); return true;
		};
		std::string reaction;
		if (!text("ObjectId", rule.objectID) || !text("SoundEvent", rule.event) || !text("StitchReaction", reaction) || !text("SfxId", rule.sfxID)) { return false; }
		if (reaction != "Chase" && reaction != "Suspicious" && reaction != "Ignore") { return false; }
		rule.reaction = reaction == "Chase" ? StitchState::Chase : StitchState::Suspicious;
		rule.ignore = reaction == "Ignore";
		for (auto field : { std::pair{ "Radius", &rule.radius }, { "MinImpactSpeed", &rule.minImpactSpeed }, { "Duration", &rule.duration }, { "Cooldown", &rule.cooldown } })
		{
			if (!row.HasMember(field.first) || !row[field.first].IsNumber()) { return false; }
			*field.second = row[field.first].GetFloat();
			if (!std::isfinite(*field.second) || *field.second < 0.0f || *field.second > 100000.0f) { return false; }
		}
		if (!row.HasMember("CrossFloor") || !row["CrossFloor"].IsBool() || !row.HasMember("IgnoreRadius") || !row["IgnoreRadius"].IsBool() || !row.HasMember("Priority") || !row["Priority"].IsInt()) { return false; }
		rule.crossFloor = row["CrossFloor"].GetBool(); rule.ignoreRadius = row["IgnoreRadius"].GetBool(); rule.priority = row["Priority"].GetInt();
		candidate.push_back(std::move(rule));
	}
	rules = std::move(candidate);
	Reset();
	return true;
}

float ObjectSoundComponent::Trigger(const std::string& instance, const std::string& kind, const std::string& event,
	const Vector3& position, float impactSpeed, const ContentSoundSettings* settings)
{
	float heard = 0.0f;
	const std::string key = instance + "/" + event;
	for (const Cooldown& cooldown : cooldowns) { if (cooldown.key == key && cooldown.remaining > 0.0f) { return heard; } }
	// The object's own authored rows win over the shared JSON rule for this event.
	const std::vector<ObjectSoundRule>* authored = nullptr;
	if (const auto found = instanceRules.find(instance); found != instanceRules.end())
		for (const auto& rule : found->second)
			if (rule.event == event) { authored = &found->second; break; }
	for (const auto& rule : authored ? *authored : rules)
	{
		const bool impact=event=="Step"||event=="Bump"||event=="Fall";
		if ((!authored && rule.objectID != kind) || rule.event != event || (impact&&impactSpeed < rule.minImpactSpeed)) { continue; }
		auto effective = rule;
		if (settings && settings->hearingRadius)
		{
			effective.radius = *settings->hearingRadius;
			effective.ignoreRadius = false;
		}
		if (!effective.ignore) { heard = (std::max)(heard, effective.radius); active.push_back({std::move(effective), position, (std::max)(rule.duration, 0.00001f)}); }
		const float volume = (settings ? settings->volume : 1.0f) * rule.volume;
		if (!rule.sfxID.empty() && volume > 0.0f)
		{
			audioEvents.push_back({rule.sfxID, position, volume, !rule.wav.empty() ? rule.wav : settings ? settings->wav : std::string{}});
		}
		cooldowns.push_back({ key, rule.cooldown });
	}
	return heard;
}

std::vector<ObjectAudioEvent> ObjectSoundComponent::DrainAudioEvents()
{
	std::vector<ObjectAudioEvent> result;
	result.swap(audioEvents);
	return result;
}

void ObjectSoundComponent::Step(float deltaTime, HearingComponent& hearing, const PrototypeConfig& config)
{
	for (auto& event : active)
	{
		hearing.Emit(event.position, event.rule.radius, SoundKind::Object, false, config.FloorAt(event.position.y),
			event.rule.crossFloor, event.rule.ignoreRadius, event.rule.priority, event.rule.reaction);
		event.remaining -= deltaTime;
	}
	std::erase_if(active, [](const Active& value) { return value.remaining <= 0.0f; });
	for (auto& cooldown : cooldowns) { cooldown.remaining -= deltaTime; }
	std::erase_if(cooldowns, [](const Cooldown& value) { return value.remaining <= 0.0f; });
}
