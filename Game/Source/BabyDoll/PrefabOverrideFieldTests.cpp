#include "ContentAuthoringTests.h"
#include "Paths.h"
#include <rapidjson/document.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace
{
bool ReadJson(const std::filesystem::path& path, rapidjson::Document& out)
{
	std::ifstream file(path, std::ios::binary);
	if (!file) return false;
	const std::string text((std::istreambuf_iterator<char>(file)), {});
	out.Parse(text.c_str());
	return !out.HasParseError() && out.IsObject() && out.HasMember("objects") && out["objects"].IsArray();
}

// True when the prefab object `target` has component `type` with a saved `field`.
bool PrefabHasField(const rapidjson::Document& prefab, const std::string& target, const std::string& type, const std::string& field)
{
	for (const auto& object : prefab["objects"].GetArray())
	{
		if (!object.HasMember("id") || target != object["id"].GetString() || !object.HasMember("components")) continue;
		for (const auto& component : object["components"].GetArray())
			if (component.HasMember("type") && type == component["type"].GetString())
				return component.HasMember("fields") && component["fields"].HasMember(field.c_str());
		return true; // component removed from the prefab: the engine skips it on load
	}
	return true; // target removed from the prefab: the engine warns on load
}
}

// The editor saves an instance's override only for fields the prefab file
// itself stores (engine CollectPrefabOverrides compares the prefab's fields).
// An override of a field missing from its prefab is applied on load but lost
// on the next save, so every map override must name a field its prefab has.
auto ContentAuthoringTests::CheckPrefabOverrideFields() -> void
{
	std::filesystem::path maps;
	if (!Paths::GetAbsolutePath("Game/Content/Maps", maps)) { Check(false, "maps folder resolves"); return; }
	std::map<std::string, rapidjson::Document> prefabs;
	int overrides = 0, missing = 0;
	for (const auto& entry : std::filesystem::directory_iterator(maps))
	{
		const auto name = entry.path().filename().string();
		if (!name.ends_with(".level.json")) continue;
		rapidjson::Document map;
		if (!ReadJson(entry.path(), map)) { Check(false, ("map parses: " + name).c_str()); continue; }
		for (const auto& object : map["objects"].GetArray())
		{
			if (!object.HasMember("prefab") || !object.HasMember("overrides") || !object["overrides"].IsArray()) continue;
			const std::string prefabPath = object["prefab"].GetString();
			auto found = prefabs.find(prefabPath);
			if (found == prefabs.end())
			{
				std::filesystem::path absolute;
				rapidjson::Document prefab;
				if (!Paths::GetAbsolutePath(prefabPath, absolute) || !ReadJson(absolute, prefab)) continue;
				found = prefabs.emplace(prefabPath, std::move(prefab)).first;
			}
			for (const auto& o : object["overrides"].GetArray())
			{
				if (!o.HasMember("target") || !o.HasMember("component") || !o.HasMember("field")) continue;
				++overrides;
				if (PrefabHasField(found->second, o["target"].GetString(), o["component"].GetString(), o["field"].GetString())) continue;
				++missing;
				std::printf("  override kept only until the next save: %s / %s / %s.%s (add the field to %s)\n", name.c_str(),
					object.HasMember("name") ? object["name"].GetString() : "?", o["component"].GetString(), o["field"].GetString(),
					prefabPath.c_str());
			}
		}
	}
	std::printf("  prefab overrides checked: %d\n", overrides);
	Check(overrides > 0 && missing == 0, "every map override names a field its prefab stores, so an editor save keeps it");
}
