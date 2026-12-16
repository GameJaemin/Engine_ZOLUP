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
	// glTF 재질 이름 -> 재질 파일 경로. 그 재질을 쓰는 메시의 재질을 이 파일로 바꾼다(예: 털 재질). Characters.json의 materials다.
	std::unordered_map<std::string, std::string> materials;
	std::string anchorNode;
	std::string headAnchorNode = "head";
	// 미끼(오리·라디오)를 머리 위에 얹을 때 머리 뼈 위치에서 위로 올리는 거리(cm). 머리 꼭대기에 닿게 맞춘다.
	float headCarryOffset = 0.0f;
	// 머리 위 운반: carryArms 클립에서 두 팔(clavicle_l/r 아래)만 가져와 이 시각(초)의 자세로 고정한다.
	// 하체·몸통은 평소 대기/걷기/달리기 그대로다.
	float carryArmsTime = 0.0f;
	float height = 0.0f;
	float yaw = 0.0f;
	float groundOffset = 0.0f;
	// 순찰 중 랜덤 동작(fidget) 간격(초). Characters.json의 fidgetMin/fidgetMax로 바꾼다. 0이면 끈다.
	float fidgetMinSeconds = 8.0f;
	float fidgetMaxSeconds = 15.0f;
	// Smash·Scream 같은 전신 클립이 촉수 열린 포즈(Tentacle_Loop 첫 포즈)에서 시작·끝나는지. 문서 기준은 true.
	// false면 전신 클립이 닫힌 포즈로 시작·끝난다고 보고, 열려 있던 촉수를 거둬들인 뒤 재생한다.
	bool fullBodyTentaclesOpen = true;
	// Tentacle_Out(촉수가 튀어나오는 동작)을 몇 초에 걸쳐 재생할지. 0이면 클립 길이 그대로(1초).
	// Characters.json의 tentacleOutSeconds로 바꾼다. Out은 끝까지 재생한 뒤 Tentacle_Loop로 넘어간다.
	float tentacleOutSeconds = 0.0f;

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
		"scared", "stumbleRight", "hideExit", "wake", "wakeSit", "crawlEnter", "crawlExit", "pickup", "carryArms", "carryIdle", "carryWalk", "carryRun", "putDown", "interactCarry"};
	static constexpr std::array monster{"idle", "walk", "run", "look", "roar", "smash", "catch", "listen", "fidget", "tentacleOut", "tentacleLoop", "tentacleIn", "climb"};
	if (stitch) { return monster; }
	return player;
}

bool LoadBabyDollCharacters(const std::filesystem::path& path, BabyDollCharacters& characters);
