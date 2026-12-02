#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <array>
#include <filesystem>
#include <span>

struct BabyDollCharacter
{
	std::string modelPath;
	std::unordered_map<std::string, std::string> clips;
	std::string anchorNode;
	float height = 0.0f;
	float yaw = 0.0f;
	float groundOffset = 0.0f;

	bool IsCustom() const { return !modelPath.empty(); }
	std::string_view Clip(std::string_view role) const
	{
		const auto found = clips.find(std::string(role));
		return found != clips.end() ? found->second : clips.at("idle");
	}
};

struct BabyDollCharacters
{
	BabyDollCharacter player, stitch;
};

inline std::span<const char* const> BabyDollCharacterRoles(bool stitch)
{
	static constexpr std::array player{"idle", "walk", "run", "jog", "stumble", "interact", "hide", "crawl", "ladder", "hang", "caught"};
	static constexpr std::array monster{"idle", "walk", "run", "look", "roar", "smash", "catch"};
	if (stitch) { return monster; }
	return player;
}

bool LoadBabyDollCharacters(const std::filesystem::path& path, BabyDollCharacters& characters);
bool ValidateBabyDollCharacters(const BabyDollCharacters& characters, std::string& error);
bool SaveBabyDollCharacters(const std::filesystem::path& path, const BabyDollCharacters& characters, std::string& error);
