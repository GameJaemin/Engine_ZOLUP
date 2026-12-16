#pragma once

#include "PrototypeTypes.h"
#include "SoundVariation.h"
#include "SoundscapeMix.h"

#include "Audio/SoundGroupID.h"
#include "Audio/SoundID.h"

#include <array>
#include <chrono>
#include <cmath>
#include <utility>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class AudioClip;
class AudioSystem;

/** 효과음 목록의 볼륨(0~1)과 재생 속도(0.25~4)가 게임 데이터 범위 안이면 true다. */
inline bool IsValidCueSetting(float volume, float pitch)
{
	return std::isfinite(volume) && volume >= 0.0f && volume <= 1.0f && std::isfinite(pitch) && pitch >= 0.25f && pitch <= 4.0f;
}

struct BabyDollSoundCue
{
	std::vector<std::shared_ptr<const AudioClip>> clips;
	std::vector<std::shared_ptr<const AudioClip>> muffledClips;
	std::shared_ptr<const AudioClip> replacement;
	std::optional<std::size_t> lastVariant;
	float volumeMin = 1.0f;
	float volumeMax = 1.0f;
	float pitchMin = 1.0f;
	float pitchMax = 1.0f;
	float minDistanceCm = 100.0f;
	float maxDistanceCm = 0.0f;
	float minGain = 0.0f;
	float heightCm = 0.0f;
	bool spatial = true;
	bool followsMonster = false;
	bool looping = false;
	BabyDollSoundBus bus = BabyDollSoundBus::World;
	int priority = 2;
	int maxInstances = 2;
	float cooldownSeconds = 0.0f;
	float cooldownRemaining = 0.0f;
	float delaySeconds = 0.0f;
};

struct BabyDollSoundVoice
{
	SoundID id;
	bool spatial = true;
	bool followsMonster = false;
	float heightCm = 0.0f;
	std::string cueID;
	BabyDollSoundBus bus = BabyDollSoundBus::World;
	int priority = 2;
	float baseVolume = 1.0f;
	float requestedVolume = 1.0f;
	float retireTime = 0.0f;
	bool retiring = false;
	bool looping = false;
	std::string loopSource;
	std::string wav;
	float cueVolume = 1.0f;
};

struct BabyDollPendingSound
{
	std::string cueID;
	Vector3 position;
	float volumeScale = 1.0f;
	float remaining = 0.0f;
	std::string wav;
	std::string loopSource;
};

/** 게임 청각 판정과 독립적인 표현 계층이다. 재생은 엔진 AudioSystem으로 하며 그 AudioSystem보다 먼저 Shutdown한다. */
class BabyDollAudio
{
public:
	/** 효과음 목록을 읽고 system으로 재생할 준비를 한다. group은 재생이 속할 World 소리 묶음이며, 묶음 없음이면 묶음 없는 청취자로 듣는다. */
	bool Initialize(AudioSystem& system, SoundGroupID group = {});
	void SetDoorCueOverrides(const std::string& openWav, const std::string& closeWav);
	void Shutdown();
	void Reset();
	void StopAll();
	/** Game-authored positional loops; presentation only, no AI hearing stimulus. */
	void UpdateLoop(std::string_view cueID, const Vector3& position, bool enabled,
		float volumeScale = 1.0f, std::string_view wav = {}, std::string_view source = {});
	bool Play(std::string_view cueID, const Vector3& position = {}, float volumeScale = 1.0f, std::string_view wav = {});
	/** 재생 중인 cueID 소리를 짧게 줄여 끈다(유인 오리·라디오가 끝나거나 부서질 때). */
	void StopCue(std::string_view cueID) { RetireCue(cueID); }
	/** 메뉴·타이틀 소리. 일시정지 중 StopAll이 끄지 않으며 2D 큐만 재생한다. */
	bool PlayInterface(std::string_view cueID);
	/** 타이틀 음악처럼 메뉴에서 도는 2D 루프. enabled가 거짓이면 페이드아웃한다. */
	void UpdateInterfaceLoop(std::string_view cueID, bool enabled);
	/** 화면에 표시하는 보간 위치로 재생 중인 괴물 부착 음원을 이동한다. */
	void UpdateMonsterPosition(const Vector3& position);
	/** 고정 시뮬레이션 틱에서 실제 이동량과 BPM을 전달한다. deltaTime은 초다. */
	void Step(float deltaTime, const BabyDollAudioFrame& frame);
	/** 전시관 등기구의 고정 모노 루프. 소등/거리 이탈은 부드럽게 음소거한다. */
	bool UpdateLampNoise(std::size_t index, const Vector3& position, float gain, std::string_view wav = {},
		float minDistanceCm = LampNoiseNearDistanceCm, float maxDistanceCm = LampNoiseFarDistanceCm);
	std::size_t GetCueCount() const { return cues.size(); }
	/** 설정의 배경음(Music 버스)·효과음(그 밖) 배율, 0~2. 재생 중인 소리에도 바로 반영한다. */
	void SetCategoryVolumes(float music, float effects);
	float GetEffectsVolume() const { return effectsVolume; }

private:
	bool StartCue(std::string_view cueID, const Vector3& position, float volumeScale, std::string_view wav, bool fromQueue, std::string_view loopSource = {});
	bool IsCueActive(std::string_view cueID) const;
	void RetireCue(std::string_view cueID);
	void UpdateMix();
	float VoiceVolume(const BabyDollSoundVoice& voice) const;
	float CategoryVolume(BabyDollSoundBus bus) const { return bus == BabyDollSoundBus::Music ? musicVolume : effectsVolume; }

private:
	struct LampNoiseVoice
	{
		std::optional<SoundID> id;
		float gain = 0.0f;
		std::string wav;
		std::shared_ptr<const AudioClip> clip;
		float minDistanceCm = 0.0f;
		float maxDistanceCm = 0.0f;
	};
	std::shared_ptr<const AudioClip> lampNoise;
	std::vector<LampNoiseVoice> lampVoices = std::vector<LampNoiseVoice>(10);
	AudioSystem* audioSystem = nullptr;
	// 모든 재생에 넣는 World 소리 묶음이다.
	SoundGroupID soundGroup;
	std::unordered_map<std::string, BabyDollSoundCue> cues;
	std::vector<BabyDollSoundVoice> playing;
	std::vector<BabyDollPendingSound> pending;
	// 메뉴 소리와 타이틀 루프. playing과 따로 두어 일시정지 중 StopAll에도 남는다.
	std::vector<SoundID> interfaceVoices;
	std::optional<SoundID> interfaceLoop;
	std::vector<std::pair<SoundID, std::chrono::steady_clock::time_point>> retiringInterfaceLoops;
	std::string interfaceLoopCue;
	float interfaceLoopVolume = 0.0f;
	float musicVolume = 1.0f;
	float effectsVolume = 1.0f;
	bool leftFoot = true;
	std::mt19937 random{ std::random_device{}() };
	FootstepSoundClock playerSteps;
	FootstepSoundClock monsterSteps;
	Vector3 previousPlayer;
	Vector3 previousMonster;
	PlayerMode previousMode = PlayerMode::Moving;
	StitchAction previousAction = StitchAction::Moving;
	StitchState previousMonsterState = StitchState::Patrol;
	float heartPhase = 0.0f;
	float monsterVoiceTime = 6.0f;
	float impactFocusTime = 0.0f;
	float obstructionGain = 1.0f;
	BabyDollAudioFrame currentFrame;
	SoundscapeMix mix;
	bool initializedPosition = false;
};
