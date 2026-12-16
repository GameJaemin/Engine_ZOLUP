#include "BabyDollAudio.h"

#include "AssetManager.h"
#include "Audio/AudioClip.h"
#include "Audio/AudioSystem.h"
#include "Core/Log.h"
#include "Paths.h"

#include <rapidjson/document.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <utility>

bool BabyDollAudio::Initialize(AudioSystem& system, SoundGroupID group)
{
	Shutdown();
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/AudioCues.json", path)) { return false; }
	std::ifstream file(path);
	if (!file) { return false; }
	const std::string json((std::istreambuf_iterator<char>(file)), {});
	rapidjson::Document document;
	document.Parse(json.c_str());
	if (document.HasParseError() || !document.IsObject()) { return false; }
	std::unordered_map<std::string, BabyDollSoundCue> candidate;
	for (rapidjson::Value::ConstMemberIterator member = document.MemberBegin(); member != document.MemberEnd(); ++member)
	{
		const rapidjson::Value& row = member->value;
		if (!row.IsObject() || !row.HasMember("files") || !row["files"].IsArray() || row["files"].Empty()) { return false; }
		BabyDollSoundCue cue;
		const std::pair<const char*, float*> fields[] = { {"volumeMin", &cue.volumeMin}, {"volumeMax", &cue.volumeMax}, {"pitchMin", &cue.pitchMin}, {"pitchMax", &cue.pitchMax}, {"minDistanceCm", &cue.minDistanceCm} };
		for (const std::pair<const char*, float*>& field : fields)
		{
			if (!row.HasMember(field.first) || !row[field.first].IsNumber()) { return false; }
			*field.second = row[field.first].GetFloat();
		}
		if (!IsValidCueSetting(cue.volumeMin, cue.pitchMin) || !IsValidCueSetting(cue.volumeMax, cue.pitchMax)) { return false; }
		if (cue.volumeMin > cue.volumeMax || cue.pitchMin > cue.pitchMax || !std::isfinite(cue.minDistanceCm) || cue.minDistanceCm <= 0.0f) { return false; }
		if (!row.HasMember("spatial") || !row["spatial"].IsBool()) { return false; }
		cue.spatial = row["spatial"].GetBool();
		if (row.HasMember("followsMonster"))
		{
			if (!row["followsMonster"].IsBool()) { return false; }
			cue.followsMonster = row["followsMonster"].GetBool();
		}
		if (cue.followsMonster && !cue.spatial) { return false; }
		if (row.HasMember("bus"))
		{
			if (!row["bus"].IsString()) { return false; }
			const std::string_view bus = row["bus"].GetString();
			if (bus == "player") { cue.bus = BabyDollSoundBus::Player; }
			else if (bus == "threat") { cue.bus = BabyDollSoundBus::Threat; }
			else if (bus == "world") { cue.bus = BabyDollSoundBus::World; }
			else if (bus == "heart") { cue.bus = BabyDollSoundBus::Heart; }
			else if (bus == "room") { cue.bus = BabyDollSoundBus::Room; }
			else if (bus == "impact") { cue.bus = BabyDollSoundBus::Impact; }
			else if (bus == "music") { cue.bus = BabyDollSoundBus::Music; }
			else { return false; }
		}
		if (row.HasMember("looping"))
		{
			if (!row["looping"].IsBool()) { return false; }
			// 루프는 Room(공간 공기·배치 음원), Music(드론·추격 음악), Threat(괴물 숨소리)만 쓴다.
			cue.looping = row["looping"].GetBool();
			if (cue.looping && cue.bus != BabyDollSoundBus::Room && cue.bus != BabyDollSoundBus::Music && cue.bus != BabyDollSoundBus::Threat) { return false; }
		}
		for (const std::pair<const char*, float*>& field : {std::pair{"cooldownSeconds", &cue.cooldownSeconds}, std::pair{"delaySeconds", &cue.delaySeconds}})
		{
			if (!row.HasMember(field.first)) { continue; }
			if (!row[field.first].IsNumber()) { return false; }
			*field.second = row[field.first].GetFloat();
			if (!std::isfinite(*field.second) || *field.second < 0.0f || *field.second > 5.0f) { return false; }
		}
		for (const std::pair<const char*, int*>& field : {std::pair{"priority", &cue.priority}, std::pair{"maxInstances", &cue.maxInstances}})
		{
			if (!row.HasMember(field.first)) { continue; }
			if (!row[field.first].IsInt()) { return false; }
			*field.second = row[field.first].GetInt();
			if (*field.second < 0 || *field.second > 8 || (field.second == &cue.maxInstances && *field.second == 0)) { return false; }
		}
		if (row.HasMember("heightCm"))
		{
			if (!row["heightCm"].IsNumber()) { return false; }
			cue.heightCm = row["heightCm"].GetFloat();
			if (!std::isfinite(cue.heightCm) || cue.heightCm < 0.0f || cue.heightCm > 500.0f) { return false; }
		}
		if (row.HasMember("maxDistanceCm"))
		{
			if (!row["maxDistanceCm"].IsNumber()) { return false; }
			cue.maxDistanceCm = row["maxDistanceCm"].GetFloat();
			if (!std::isfinite(cue.maxDistanceCm) || cue.maxDistanceCm <= cue.minDistanceCm) { return false; }
		}
		if (row.HasMember("minGain"))
		{
			if (!row["minGain"].IsNumber() || cue.maxDistanceCm <= 0.0f) { return false; }
			cue.minGain = row["minGain"].GetFloat();
			if (!std::isfinite(cue.minGain) || cue.minGain < 0.0f || cue.minGain > 1.0f) { return false; }
		}
		for (const rapidjson::Value& clipPath : row["files"].GetArray())
		{
			if (!clipPath.IsString()) { return false; }
			std::shared_ptr<const AudioClip> clip = AssetManager::Get().LoadAudioClip(clipPath.GetString());
			if (!clip || (cue.spatial && clip->GetChannelCount() != 1)) { return false; }
			cue.clips.push_back(std::move(clip));
		}
		if (row.HasMember("muffledFiles"))
		{
			if (!row["muffledFiles"].IsArray() || row["muffledFiles"].Size() != cue.clips.size()) { return false; }
			for (const rapidjson::Value& clipPath : row["muffledFiles"].GetArray())
			{
				if (!clipPath.IsString()) { return false; }
				std::shared_ptr<const AudioClip> clip = AssetManager::Get().LoadAudioClip(clipPath.GetString());
				if (!clip || clip->GetChannelCount() != 1) { return false; }
				cue.muffledClips.push_back(std::move(clip));
			}
		}
		if (!candidate.emplace(member->name.GetString(), std::move(cue)).second) { return false; }
	}
	for (const char* required : {"player_step_l", "player_step_r", "player_step_l_concrete", "player_step_r_concrete", "crawl_step_l", "crawl_step_r", "ladder_step", "monster_step", "monster_step_chase", "monster_breath_patrol", "monster_breath_chase", "monster_strain", "monster_alert", "heartbeat", "heartbeat_fast", "heartbeat_rapid", "mistake", "roar", "caught", "hide_in", "hide_out", "door_open", "door_open_fast", "door_open_slow", "door_close", "table_break", "crate_bump", "room_tone", "room_tone_b1f", "music_drone_1f", "music_drone_b1f", "music_chase", "music_chase_start", "music_chase_end"})
	{
		if (!candidate.contains(required)) { return false; }
	}
	lampNoise = AssetManager::Get().LoadAudioClip("Game/Content/BabyDoll/Audio/LampNoise.wav");
	if (!lampNoise || lampNoise->GetChannelCount() != 1) { lampNoise.reset(); return false; }
	cues = std::move(candidate);
	audioSystem = &system;
	soundGroup = group;
	return true;
}

void BabyDollAudio::SetDoorCueOverrides(const std::string& openWav, const std::string& closeWav)
{
	for (const auto& [id, path] : {std::pair{"door_open", &openWav}, {"door_close", &closeWav}})
	{
		const auto cue = cues.find(id);
		if (cue == cues.end()) { continue; }
		cue->second.replacement = path->empty() ? nullptr : AssetManager::Get().LoadAudioClip(*path);
	}
}

void BabyDollAudio::Shutdown()
{
	Reset();
	if (audioSystem)
	{
		for (const SoundID id : interfaceVoices) { audioSystem->StopSound(id); }
		for (const auto& loop : retiringInterfaceLoops) { audioSystem->StopSound(loop.first); }
		if (interfaceLoop) { audioSystem->StopSound(*interfaceLoop); }
	}
	interfaceVoices.clear();
	retiringInterfaceLoops.clear();
	interfaceLoop.reset();
	interfaceLoopCue.clear();
	cues.clear();
	lampNoise.reset();
	audioSystem = nullptr;
	soundGroup = {};
}

void BabyDollAudio::Reset()
{
	StopAll();
	playerSteps.Reset();
	monsterSteps.Reset();
	heartPhase = impactFocusTime = 0.0f;
	leftFoot = true;
	monsterVoiceTime = 6.0f;
	obstructionGain = 1.0f;
	currentFrame = {};
	mix = CalculateSoundscapeMix(currentFrame, 0.0f);
	initializedPosition = false;
	previousMode = PlayerMode::Moving;
	previousAction = StitchAction::Moving;
	previousMonsterState = StitchState::Patrol;
	for (std::pair<const std::string, BabyDollSoundCue>& cue : cues) { cue.second.cooldownRemaining = 0.0f; }
}

void BabyDollAudio::StopAll()
{
	if (audioSystem)
	{
		for (const BabyDollSoundVoice& voice : playing) { audioSystem->StopSound(voice.id); }
	}
	for (LampNoiseVoice& voice : lampVoices)
	{
		if (audioSystem && voice.id) { audioSystem->StopSound(*voice.id); }
		voice = {};
	}
	playing.clear();
	pending.clear();
}

bool BabyDollAudio::Play(std::string_view cueID, const Vector3& position, float volumeScale, std::string_view wav)
{
	return StartCue(cueID, position, volumeScale, wav, false);
}

void BabyDollAudio::UpdateMonsterPosition(const Vector3& position)
{
	if (!audioSystem) { return; }
	std::erase_if(playing, [this](const BabyDollSoundVoice& voice) { return !audioSystem->IsSoundPlaying(voice.id); });
	for (const BabyDollSoundVoice& voice : playing)
	{
		if (voice.followsMonster) { audioSystem->SetSoundLocation(voice.id, position + Vector3{0.0f, voice.heightCm, 0.0f}); }
	}
}

void BabyDollAudio::Step(float deltaTime, const BabyDollAudioFrame& frame)
{
	if (!audioSystem || !std::isfinite(deltaTime) || deltaTime <= 0.0f) { return; }
	currentFrame = frame;
	for (std::pair<const std::string, BabyDollSoundCue>& cue : cues) { cue.second.cooldownRemaining = (std::max)(0.0f, cue.second.cooldownRemaining - deltaTime); }
	impactFocusTime = (std::max)(0.0f, impactFocusTime - deltaTime);
	mix = CalculateSoundscapeMix(frame, std::clamp(impactFocusTime / 0.35f, 0.0f, 1.0f));
	const float obstructionTarget = !frame.sameFloor ? 0.12f : frame.occluded ? 0.3f : 1.0f;
	obstructionGain += (obstructionTarget - obstructionGain) * PrototypeMath::Response(8.0f, deltaTime);
	for (BabyDollSoundVoice& voice : playing)
	{
		if (!voice.retiring) { continue; }
		voice.retireTime -= deltaTime;
		if (voice.retireTime <= 0.0f) { audioSystem->StopSound(voice.id); }
	}
	std::erase_if(playing, [this](const BabyDollSoundVoice& voice) { return !audioSystem->IsSoundPlaying(voice.id); });
	std::vector<BabyDollPendingSound> ready;
	for (BabyDollPendingSound& request : pending)
	{
		request.remaining -= deltaTime;
		if (request.remaining <= 0.0f) { ready.push_back(request); }
	}
	std::erase_if(pending, [](const BabyDollPendingSound& request) { return request.remaining <= 0.0f; });
	for (const BabyDollPendingSound& request : ready) { StartCue(request.cueID, request.position, request.volumeScale, request.wav, true, request.loopSource); }

	if (!initializedPosition)
	{
		previousPlayer = frame.playerPosition;
		previousMonster = frame.monsterPosition;
		initializedPosition = true;
	}
	const float distance = frame.ownWalkSpeed >= 0.0f ? frame.ownWalkSpeed * deltaTime : PrototypeMath::Distance(frame.playerPosition, previousPlayer);
	const float monsterDistance = PrototypeMath::Distance(frame.monsterPosition, previousMonster);
	previousPlayer = frame.playerPosition;
	previousMonster = frame.monsterPosition;
	if (frame.mode != previousMode)
	{
		playerSteps.Reset();
		if (frame.mode == PlayerMode::Caught)
		{
			StopAll();
			Play("caught", frame.monsterPosition);
		}
	}
	// 엑셀 A1 앰비언스·M1 드론: 층마다 다른 루프. 같은 출처 이름이라 층이 바뀌면 이전 루프는 페이드아웃된다.
	UpdateLoop(frame.basement ? "room_tone_b1f" : "room_tone", {}, true, 1.0f, {}, "amb.room");
	const bool chaseMusic = frame.monsterEnabled && frame.mode != PlayerMode::Caught && frame.monsterState == StitchState::Chase;
	UpdateLoop(frame.basement ? "music_drone_b1f" : "music_drone_1f", {}, !chaseMusic && frame.mode != PlayerMode::Caught, 1.0f, {}, "music.drone");
	UpdateLoop("music_chase", {}, chaseMusic, 1.0f, {}, "music.chase");
	const bool wasChasing = previousMonsterState == StitchState::Chase;
	// 추격 시작: 엑셀 M5 심장 스팅거 + 02_Player/06_ChaseStinger 쾅(쿨다운은 큐에 있음)
	if (chaseMusic && !wasChasing) { Play("music_chase_start"); Play("chase_stinger"); }
	else if (!chaseMusic && wasChasing && frame.mode != PlayerMode::Caught) { Play("music_chase_end"); }
	// 숨기 B안: 숨는 순간·나오는 순간 천 스윽
	if (frame.mode == PlayerMode::Hidden && previousMode != PlayerMode::Hidden) { Play("hide_in"); }
	else if (frame.mode != PlayerMode::Hidden && previousMode == PlayerMode::Hidden && frame.mode != PlayerMode::Caught) { Play("hide_out"); }
	if (!frame.monsterEnabled)
	{
		for (const BabyDollSoundVoice& voice : playing)
		{
			if (voice.followsMonster) { audioSystem->StopSound(voice.id); }
		}
		std::erase_if(playing, [](const BabyDollSoundVoice& voice) { return voice.followsMonster; });
	}
	const bool moving = frame.mode == PlayerMode::Moving || frame.mode == PlayerMode::Ladder || frame.mode == PlayerMode::Crawling;
	if (moving && distance > 0.001f)
	{
		const float speed = distance / deltaTime;
		const float sprint = std::clamp((speed - 300.0f) / (std::max)(1.0f, frame.maxSpeed - 300.0f), 0.0f, 1.0f);
		const float stride = frame.mode == PlayerMode::Ladder ? frame.ladderStepCm * 2.0f : frame.strideCm * (1.0f + sprint * 0.7f);
		if (playerSteps.Advance(distance, stride))
		{
			// 발소리 C안·기어가기 B안: 왼발(가벼움)과 오른발을 번갈아, 1F 대리석 / B1F 콘크리트.
			std::string cue = frame.mode == PlayerMode::Ladder ? "ladder_step" : frame.mode == PlayerMode::Crawling ? (leftFoot ? "crawl_step_l" : "crawl_step_r") :
				std::string(leftFoot ? "player_step_l" : "player_step_r") + (frame.basement ? "_concrete" : "");
			leftFoot = !leftFoot;
			Play(cue, frame.playerPosition, 0.65f + 0.35f * sprint);
		}
	}
	else { playerSteps.Reset(); }
	if (frame.monsterEnabled && frame.action == StitchAction::Moving && frame.mode != PlayerMode::Caught && monsterDistance > 0.001f)
	{
		const bool chasing = frame.monsterState == StitchState::Chase;
		if (monsterSteps.Advance(monsterDistance, chasing ? 200.0f : 260.0f)) { Play(chasing ? "monster_step_chase" : "monster_step", frame.monsterPosition); }
	}
	else { monsterSteps.Reset(); }
	// 순찰 D안·추격 E안 숨소리 루프. 포효·잡기 동안은 멈춘다.
	const bool breathing = frame.monsterEnabled && frame.mode != PlayerMode::Caught && frame.action != StitchAction::Roaring;
	UpdateLoop(frame.monsterState == StitchState::Chase ? "monster_breath_chase" : "monster_breath_patrol", frame.monsterPosition, breathing, 1.0f, {}, "monster.breath");
	if (frame.monsterEnabled && frame.mode != PlayerMode::Caught)
	{
		if (ShouldPlayMonsterAlert(frame, previousMonsterState))
		{
			RetireCue("roar");
			Play("monster_alert", frame.monsterPosition);
		}
		else if (frame.action == StitchAction::Roaring && previousAction != StitchAction::Roaring && !IsCueActive("monster_alert")) { Play("roar", frame.monsterPosition); }
		if (frame.action == StitchAction::Smashing && previousAction != StitchAction::Smashing) { Play("monster_strain", frame.monsterPosition); }
	}
	if (frame.mode != PlayerMode::Caught && std::isfinite(frame.bpm) && frame.bpm > 0.0f)
	{
		heartPhase += deltaTime * frame.bpm / 60.0f;
		if (heartPhase >= 1.0f)
		{
			heartPhase = std::fmod(heartPhase, 1.0f);
			// 쿵-덕 간격이 박자에 맞는 테이크: 느림 / 보통 / 빠름
			const char* beat = frame.bpm < 110.0f ? "heartbeat" : frame.bpm < 135.0f ? "heartbeat_fast" : "heartbeat_rapid";
			if (frame.heartbeat) { Play(beat, {}, HeartbeatPresentationGain(frame.bpm)); }
		}
	}
	UpdateMix();
	previousMode = frame.mode;
	previousAction = frame.action;
	previousMonsterState = frame.monsterEnabled ? frame.monsterState : StitchState::Patrol;
}

bool BabyDollAudio::StartCue(std::string_view cueID, const Vector3& position, float volumeScale, std::string_view wav, bool fromQueue, std::string_view loopSource)
{
	if (!audioSystem || !std::isfinite(volumeScale) || volumeScale <= 0.0f) { return false; }
	const auto found = cues.find(std::string(cueID));
	if (found == cues.end()) { return false; }
	BabyDollSoundCue& cue = found->second;
	if (!loopSource.empty() && !cue.looping) { return false; }
	if (!fromQueue && loopSource.empty() && cue.cooldownRemaining > 0.0f) { return false; }
	if (!fromQueue && cue.delaySeconds > 0.0f)
	{
		if (pending.size() >= 16 || std::any_of(pending.begin(), pending.end(), [cueID, loopSource](const BabyDollPendingSound& request) { return request.loopSource == loopSource && (!loopSource.empty() || request.cueID == cueID); })) { return false; }
		pending.push_back({std::string(cueID), position, volumeScale, cue.delaySeconds, std::string(wav), std::string(loopSource)});
		if (loopSource.empty()) { cue.cooldownRemaining = cue.cooldownSeconds; }
		return true;
	}
	std::erase_if(playing, [this](const BabyDollSoundVoice& voice) { return !audioSystem->IsSoundPlaying(voice.id); });
	const std::size_t instances = std::count_if(playing.begin(), playing.end(), [cueID, loopSource](const BabyDollSoundVoice& voice) { return !voice.retiring && voice.loopSource == loopSource && (!loopSource.empty() || voice.cueID == cueID); });
	if (instances >= (loopSource.empty() ? static_cast<std::size_t>(cue.maxInstances) : 1)) { return false; }
	if (playing.size() >= 12)
	{
		const auto lowest = std::min_element(playing.begin(), playing.end(), [](const BabyDollSoundVoice& left, const BabyDollSoundVoice& right) { return (left.looping ? 100 : left.priority) < (right.looping ? 100 : right.priority); });
		if (lowest == playing.end() || lowest->looping || lowest->priority >= cue.priority) { return false; }
		audioSystem->StopSound(lowest->id);
		playing.erase(lowest);
	}
	const std::optional<std::size_t> index = ChooseSoundVariant(cue.clips.size(), cue.lastVariant, random);
	if (!index) { return false; }
	std::uniform_real_distribution<float> volume(cue.volumeMin, cue.volumeMax);
	std::uniform_real_distribution<float> pitch(cue.pitchMin, cue.pitchMax);
	BabyDollSoundVoice voice;
	voice.spatial = cue.spatial;
	voice.followsMonster = cue.followsMonster;
	voice.heightCm = cue.heightCm;
	voice.cueID = cueID;
	voice.bus = cue.bus;
	voice.priority = cue.priority;
	voice.looping = cue.looping;
	voice.loopSource = loopSource;
	voice.wav = wav;
	voice.cueVolume = volume(random);
	voice.baseVolume = std::clamp(voice.cueVolume * volumeScale, 0.0f, 1.0f);
	voice.requestedVolume = VoiceVolume(voice);
	const bool muffled = !cue.muffledClips.empty() && (!currentFrame.sameFloor || currentFrame.occluded);
	const auto clip = !wav.empty() ? AssetManager::Get().LoadAudioClip(wav) :
		(cue.replacement ? cue.replacement : (muffled ? cue.muffledClips[*index] : cue.clips[*index]));
	if (!clip || (cue.spatial && clip->GetChannelCount() != 1)) { return false; }
	const float startVolume = cue.looping ? 0.0f : voice.requestedVolume;
	// 게임 소리는 World 묶음으로 재생해 World 청취자로 듣고, World가 멈추거나 파괴될 때 함께 멈추고 정리되게 한다.
	const SoundPlayOptions options{ .volume = startVolume, .isLooping = cue.looping, .pitch = pitch(random), .group = soundGroup };
	const SoundAttenuation attenuation{ .minDistanceCm = cue.minDistanceCm, .maxDistanceCm = cue.maxDistanceCm, .volumeAtMaxDistance = cue.minGain };
	const Vector3 origin = position + Vector3{0.0f, cue.heightCm, 0.0f};
	const std::optional<SoundID> id = cue.spatial ? audioSystem->PlaySoundAtLocation(clip, origin, options, attenuation) : audioSystem->PlaySound2D(clip, options);
	if (!id) { return false; }
	voice.id = *id;
	playing.push_back(voice);
	if (cue.looping) { audioSystem->FadeSoundVolume(*id, voice.requestedVolume, 0.45f); }
	if (cue.bus == BabyDollSoundBus::Impact || cueID == "monster_alert")
	{
		impactFocusTime = 0.35f;
		mix = CalculateSoundscapeMix(currentFrame, 1.0f);
	}
	if (!fromQueue && loopSource.empty()) { cue.cooldownRemaining = cue.cooldownSeconds; }
	cue.lastVariant = *index;
	return true;
}

bool BabyDollAudio::IsCueActive(std::string_view cueID) const
{
	return std::any_of(playing.begin(), playing.end(), [this, cueID](const BabyDollSoundVoice& voice) { return voice.loopSource.empty() && voice.cueID == cueID && !voice.retiring && audioSystem->IsSoundPlaying(voice.id); });
}

void BabyDollAudio::RetireCue(std::string_view cueID)
{
	for (BabyDollSoundVoice& voice : playing)
	{
		if (!voice.loopSource.empty() || voice.cueID != cueID || voice.retiring) { continue; }
		voice.retiring = true;
		voice.retireTime = 0.12f;
		audioSystem->FadeSoundVolume(voice.id, 0.0f, 0.1f);
	}
}

void BabyDollAudio::UpdateMix()
{
	for (BabyDollSoundVoice& voice : playing)
	{
		if (voice.retiring) { continue; }
		const float target = VoiceVolume(voice);
		if (std::abs(target - voice.requestedVolume) <= 0.001f) { continue; }
		voice.requestedVolume = target;
		audioSystem->FadeSoundVolume(voice.id, target, voice.looping ? 0.25f : 0.07f);
	}
}

float BabyDollAudio::VoiceVolume(const BabyDollSoundVoice& voice) const
{
	const float obstruction = voice.followsMonster && voice.cueID != "caught" ? obstructionGain : 1.0f;
	// 믹스 결과(0~1)에 설정의 배경음·효과음 배율(0~2)을 마지막에 곱한다.
	return std::clamp(voice.baseVolume * SoundscapeBusGain(voice.bus, mix) * obstruction, 0.0f, 1.0f) * CategoryVolume(voice.bus);
}


bool BabyDollAudio::UpdateLampNoise(std::size_t index, const Vector3& position, float gain, std::string_view wav, float minDistanceCm, float maxDistanceCm)
{
	if (!audioSystem || !lampNoise || index >= 256 || !std::isfinite(gain) || gain < 0.0f || gain > 1.0f) { return false; }
	if (!std::isfinite(minDistanceCm) || !std::isfinite(maxDistanceCm) || minDistanceCm <= 0.0f || maxDistanceCm <= minDistanceCm) { return false; }
	if(index>=lampVoices.size())lampVoices.resize(index+1);
	LampNoiseVoice& voice = lampVoices[index];
	if (voice.wav != wav || voice.minDistanceCm != minDistanceCm || voice.maxDistanceCm != maxDistanceCm)
	{
		if (voice.id) { audioSystem->StopSound(*voice.id); }
		voice = {};
		voice.wav = wav;
		voice.minDistanceCm = minDistanceCm;
		voice.maxDistanceCm = maxDistanceCm;
		voice.clip = wav.empty() ? lampNoise : AssetManager::Get().LoadAudioClip(wav);
		if (voice.clip && voice.clip->GetChannelCount() != 1) { voice.clip.reset(); }
	}
	if (!voice.clip) { return false; }
	if (voice.id && !audioSystem->IsSoundPlaying(*voice.id)) { voice.id.reset(); }
	if (!voice.id)
	{
		// 들릴 일이 없는 동안(타이틀, 일시정지, 다른 층)은 만들지 않는다. 이때는 매 프레임 StopAll이 정리하므로
		// 만들면 모든 램프 루프를 프레임마다 새로 만들고 지우게 된다. 처음 들릴 때 0에서 페이드 인으로 시작한다.
		if (gain <= 0.0f) { return true; }
		// 한 번 시작한 루프는 가청 범위 밖에서도 무음으로 진행해 거리 경계에서 처음부터 재생하지 않는다.
		// Keep the original secondary attenuation curve; the authored maximum is
		// where CalculateLampNoiseGain reaches silence, before this tail ends.
		const float attenuationMax = maxDistanceCm + (maxDistanceCm - minDistanceCm) * 0.5f;
		voice.id = audioSystem->PlaySoundAtLocation(voice.clip, position, { .volume = 0.0f, .isLooping = true, .pitch = 0.98f + static_cast<float>(index) * 0.004f, .group = soundGroup }, { .minDistanceCm = minDistanceCm, .maxDistanceCm = attenuationMax });
		if (!voice.id) { return false; }
		voice.gain = -1.0f;
	}
	audioSystem->SetSoundLocation(*voice.id, position);
	gain *= effectsVolume;
	if (std::abs(gain - voice.gain) > 0.0001f)
	{
		audioSystem->FadeSoundVolume(*voice.id, gain, LampNoiseFadeSeconds);
		voice.gain = gain;
	}
	return true;
}

void BabyDollAudio::UpdateLoop(std::string_view cueID, const Vector3& position, bool enabled, float volumeScale, std::string_view wav, std::string_view source)
{
	if (!audioSystem) { return; }
	const auto matches = [cueID, source](const auto& voice) {
		return voice.loopSource == source && (!source.empty() || voice.cueID == cueID);
	};
	const bool on = enabled && std::isfinite(volumeScale) && volumeScale > 0.0f;
	std::erase_if(pending, [&](const BabyDollPendingSound& request) {
		return matches(request) && (!on || request.cueID != cueID || request.wav != wav);
	});
	for (auto& request : pending)
	{
		if (matches(request)) { request.volumeScale = volumeScale; request.position = position; }
	}
	bool active = false;
	for (auto& voice : playing)
	{
		if (!matches(voice) || voice.retiring || !audioSystem->IsSoundPlaying(voice.id)) { continue; }
		if (!on || voice.cueID != cueID || voice.wav != wav)
		{
			voice.retiring = true;
			voice.retireTime = 0.12f;
			audioSystem->FadeSoundVolume(voice.id, 0.0f, 0.1f);
			continue;
		}
		active = true;
		voice.baseVolume = std::clamp(voice.cueVolume * volumeScale, 0.0f, 1.0f);
		if (voice.spatial) { audioSystem->SetSoundLocation(voice.id, position + Vector3{0.0f, voice.heightCm, 0.0f}); }
	}
	if (on && !active) { StartCue(cueID, position, volumeScale, wav, false, source); }
	UpdateMix();
}

bool BabyDollAudio::PlayInterface(std::string_view cueID)
{
	if (!audioSystem) { return false; }
	const auto found = cues.find(std::string(cueID));
	if (found == cues.end() || found->second.spatial || found->second.clips.empty()) { return false; }
	BabyDollSoundCue& cue = found->second;
	std::erase_if(interfaceVoices, [this](SoundID id) { return !audioSystem->IsSoundPlaying(id); });
	if (interfaceVoices.size() >= 4) { return false; }
	const std::optional<std::size_t> index = ChooseSoundVariant(cue.clips.size(), cue.lastVariant, random);
	if (!index) { return false; }
	std::uniform_real_distribution<float> volume(cue.volumeMin, cue.volumeMax);
	const std::optional<SoundID> id = audioSystem->PlaySound2D(cue.clips[*index], { .volume = volume(random) * CategoryVolume(cue.bus), .isLooping = false, .pitch = 1.0f, .group = soundGroup });
	if (!id) { return false; }
	cue.lastVariant = *index;
	interfaceVoices.push_back(*id);
	return true;
}

void BabyDollAudio::UpdateInterfaceLoop(std::string_view cueID, bool enabled)
{
	if (!audioSystem) { return; }
	// 페이드아웃이 끝난 루프를 정리한다. 메뉴 중에는 Step이 돌지 않아 실제 시간으로 잰다.
	const auto now = std::chrono::steady_clock::now();
	std::erase_if(retiringInterfaceLoops, [&](const std::pair<SoundID, std::chrono::steady_clock::time_point>& loop) {
		if (now < loop.second) { return false; }
		audioSystem->StopSound(loop.first);
		return true;
	});
	if (interfaceLoop && !audioSystem->IsSoundPlaying(*interfaceLoop)) { interfaceLoop.reset(); }
	if (interfaceLoop && (!enabled || interfaceLoopCue != cueID))
	{
		audioSystem->FadeSoundVolume(*interfaceLoop, 0.0f, 0.6f);
		retiringInterfaceLoops.emplace_back(*interfaceLoop, now + std::chrono::milliseconds(650));
		interfaceLoop.reset();
		interfaceLoopCue.clear();
	}
	if (!enabled || interfaceLoop) { return; }
	const auto found = cues.find(std::string(cueID));
	if (found == cues.end() || found->second.spatial || !found->second.looping || found->second.clips.empty()) { return; }
	const BabyDollSoundCue& cue = found->second;
	interfaceLoop = audioSystem->PlaySound2D(cue.clips.front(), { .volume = 0.0f, .isLooping = true, .pitch = 1.0f, .group = soundGroup });
	if (!interfaceLoop) { return; }
	interfaceLoopVolume = cue.volumeMax * CategoryVolume(cue.bus);
	audioSystem->FadeSoundVolume(*interfaceLoop, interfaceLoopVolume, 1.2f);
	interfaceLoopCue = cueID;
}

void BabyDollAudio::SetCategoryVolumes(float music, float effects)
{
	if (!std::isfinite(music) || !std::isfinite(effects)) { return; }
	music = std::clamp(music, 0.0f, 2.0f);
	effects = std::clamp(effects, 0.0f, 2.0f);
	if (music == musicVolume && effects == effectsVolume) { return; }
	musicVolume = music;
	effectsVolume = effects;
	if (!audioSystem) { return; }
	UpdateMix();
	// 메뉴의 타이틀 음악은 UpdateMix 밖에서 돈다. 슬라이더를 움직이는 동안 바로 따라가게 한다.
	if (interfaceLoop)
	{
		if (const auto found = cues.find(interfaceLoopCue); found != cues.end())
		{
			interfaceLoopVolume = found->second.volumeMax * CategoryVolume(found->second.bus);
			audioSystem->FadeSoundVolume(*interfaceLoop, interfaceLoopVolume, 0.1f);
		}
	}
}
