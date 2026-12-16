#pragma once

#include "PrototypeTypes.h"

#include <algorithm>

enum class BabyDollSoundBus { Player, Threat, World, Heart, Room, Impact, Music };

struct BabyDollAudioFrame
{
	Vector3 playerPosition;
	Vector3 monsterPosition;
	PlayerMode mode = PlayerMode::Moving;
	StitchAction action = StitchAction::Moving;
	StitchState monsterState = StitchState::Patrol;
	float bpm = 72.0f;
	float strideCm = 135.0f;
	float ladderStepCm = 42.0f;
	float maxSpeed = 680.0f;
	bool monsterEnabled = true;
	bool hidden = false;
	bool occluded = false;
	bool sameFloor = true;
	// 설정 "심장 소리". 꺼도 박동 위상은 계속 흘러 다시 켜면 박자가 맞는다.
	bool heartbeat = true;
	// B1F(지하 공장): 콘크리트 발소리, 지하 앰비언스·드론. 아니면 1F 전시관(대리석).
	bool basement = false;
	// 0 이상이면 발소리는 위치 변화 대신 이 속도(cm/s, 플레이어가 스스로 걷는 속도)로 센다.
	// 컨베이어 벨트처럼 몸이 실려 갈 때 가만히 서 있어도 발소리가 나지 않게 한다.
	float ownWalkSpeed = -1.0f;
};

struct SoundscapeMix
{
	float player = 1.0f;
	float threat = 0.85f;
	float world = 0.85f;
	float heart = 0.6f;
	float room = 0.8f;
	float impact = 1.0f;
	float music = 0.8f;
};

inline SoundscapeMix CalculateSoundscapeMix(const BabyDollAudioFrame& frame, float impactFocus)
{
	SoundscapeMix mix;
	if (frame.monsterState == StitchState::Chase)
	{
		mix.player = 0.62f; mix.threat = 1.0f; mix.world = 0.62f; mix.heart = 0.8f; mix.room = 0.35f; mix.music = 0.9f;
	}
	if (frame.hidden)
	{
		mix.player = 0.45f; mix.world = 0.7f; mix.threat = 1.0f; mix.heart = 1.0f; mix.room = 0.5f; mix.music = 0.6f;
	}
	if (frame.mode == PlayerMode::Caught)
	{
		mix.player = mix.heart = mix.music = 0.0f; mix.world = 0.15f; mix.threat = 0.8f; mix.room = 0.25f;
	}
	const float focus = std::clamp(impactFocus, 0.0f, 1.0f);
	mix.player *= 1.0f - 0.4f * focus;
	mix.world *= 1.0f - 0.35f * focus;
	mix.heart *= 1.0f - 0.5f * focus;
	mix.room *= 1.0f - 0.65f * focus;
	mix.music *= 1.0f - 0.3f * focus;
	return mix;
}

inline float SoundscapeBusGain(BabyDollSoundBus bus, const SoundscapeMix& mix)
{
	switch (bus)
	{
	case BabyDollSoundBus::Player: return mix.player;
	case BabyDollSoundBus::Threat: return mix.threat;
	case BabyDollSoundBus::World: return mix.world;
	case BabyDollSoundBus::Heart: return mix.heart;
	case BabyDollSoundBus::Room: return mix.room;
	case BabyDollSoundBus::Impact: return mix.impact;
	case BabyDollSoundBus::Music: return mix.music;
	}
	return 1.0f;
}

inline float HeartbeatPresentationGain(float bpm)
{
	const float t = std::clamp((bpm - 85.0f) / 55.0f, 0.0f, 1.0f);
	return 0.035f + 0.965f * t * t * (3.0f - 2.0f * t);
}

inline bool ShouldPlayMonsterAlert(const BabyDollAudioFrame& frame, StitchState previousState)
{
	return frame.monsterEnabled && frame.mode != PlayerMode::Caught && frame.monsterState == StitchState::Chase && previousState != StitchState::Chase;
}

inline bool CanPlayMonsterPresence(const BabyDollAudioFrame& frame)
{
	return frame.monsterEnabled && frame.mode != PlayerMode::Caught && frame.monsterState != StitchState::Chase && frame.sameFloor && !frame.occluded && PrototypeMath::Distance(frame.playerPosition, frame.monsterPosition) < 1200.0f && frame.action != StitchAction::Roaring && frame.action != StitchAction::Smashing;
}

inline constexpr float LampNoiseNearDistanceCm = 200.0f;
inline constexpr float LampNoiseFarDistanceCm = 1400.0f;
inline constexpr float LampNoiseAttenuationDistanceCm = 2000.0f;
inline constexpr float LampNoiseFadeSeconds = 0.4f;

// 소리의 위치는 점광원의 보정 좌표가 아닌 실제 등기구 중심이다.
inline float CalculateLampNoiseGain(float intensity, float baseIntensity, const Vector3& lamp, const Vector3& player, bool enabled,
	float volume = 0.22f, float minDistanceCm = LampNoiseNearDistanceCm, float maxDistanceCm = LampNoiseFarDistanceCm)
{
	if (!enabled || baseIntensity <= 0.0f || !std::isfinite(intensity) || !std::isfinite(baseIntensity)) { return 0.0f; }
	if (!std::isfinite(volume) || volume < 0.0f || volume > 1.0f || !std::isfinite(minDistanceCm) || !std::isfinite(maxDistanceCm) || minDistanceCm <= 0.0f || maxDistanceCm <= minDistanceCm) { return 0.0f; }
	if (std::floor(lamp.y / 640.0f) != std::floor((player.y + 1.0f) / 640.0f)) { return 0.0f; }
	const float distance = PrototypeMath::Distance(lamp, player + Vector3{0.0f, 105.0f, 0.0f});
	const float t = std::clamp((distance - minDistanceCm) / (maxDistanceCm - minDistanceCm), 0.0f, 1.0f);
	const float falloff = 1.0f - t * t * (3.0f - 2.0f * t);
	return volume * std::clamp(intensity / baseIntensity, 0.0f, 1.0f) * falloff;
}
