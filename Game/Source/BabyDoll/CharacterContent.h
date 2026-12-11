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
	std::string headAnchorNode = "head";
	float height = 0.0f;
	float yaw = 0.0f;
	float groundOffset = 0.0f;
	// 순찰 중 랜덤 동작(fidget) 간격(초). Characters.json의 fidgetMin/fidgetMax로 바꾼다. 0이면 끈다.
	float fidgetMinSeconds = 8.0f;
	float fidgetMaxSeconds = 15.0f;
	// Smash·Scream 같은 전신 클립이 촉수 열린 포즈(Tentacle_Loop 첫 포즈)에서 시작·끝나는지. 문서 기준은 true.
	// false면 전신 클립이 닫힌 포즈로 시작·끝난다고 보고, 열려 있던 촉수를 거둬들인 뒤 재생한다.
	bool fullBodyTentaclesOpen = true;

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
	static constexpr std::array player{"idle", "walk", "run", "jog", "walkL", "walkR", "jogL", "jogR", "runL", "runR", "stumble", "interact", "hide", "crawl", "ladder", "hang", "caught",
		"scared", "stumbleRight", "hideExit", "wake", "wakeSit", "crawlEnter", "crawlExit", "pickup", "carryIdle", "carryWalk", "carryRun", "putDown", "interactCarry"};
	static constexpr std::array monster{"idle", "walk", "run", "look", "roar", "smash", "catch", "listen", "fidget", "tentacleOut", "tentacleLoop", "tentacleIn"};
	if (stitch) { return monster; }
	return player;
}

bool LoadBabyDollCharacters(const std::filesystem::path& path, BabyDollCharacters& characters);
