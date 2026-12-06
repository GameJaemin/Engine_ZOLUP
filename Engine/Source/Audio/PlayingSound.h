#pragma once

#include "SoundID.h"
#include "SoundPlayOptions.h"

#include <miniaudio.h>

#include <memory>

class AudioClip;
struct Vector3;

class PlayingSound
{
public:
	PlayingSound(std::shared_ptr<const AudioClip> newClip, SoundID newSoundID);
	~PlayingSound();

	PlayingSound(const PlayingSound&) = delete;
	PlayingSound& operator=(const PlayingSound&) = delete;
	PlayingSound(PlayingSound&&) = delete;
	PlayingSound& operator=(PlayingSound&&) = delete;

	/** 공간 효과 없이 옵션을 적용해 재생한다. 실패한 인스턴스는 소멸할 때 정리한다. */
	bool Start(ma_engine& engine, const SoundPlayOptions& options);

	/** miniaudio 좌표계의 위치(m)에서 옵션을 적용해 재생한다. 거리 감쇠는 minDistanceMeters를 넘으면 시작하고, maxDistanceMeters가 양수이면 그 거리에서 무음이 된다. 0이면 무음이 되지 않는다. 실패한 인스턴스는 소멸할 때 정리한다. */
	bool Start(ma_engine& engine, const Vector3& audioPosition, float minDistanceMeters, float maxDistanceMeters, const SoundPlayOptions& options);

	/** 초기화된 소리의 위치를 바꾼다. 위치는 miniaudio 좌표계의 미터 단위다. */
	bool SetPosition(const Vector3& audioPosition);

	/** 볼륨 배율을 fadeMilliseconds 동안 현재 값에서 volume까지 바꾼다. 0이면 바로 적용한다. */
	bool SetVolume(float volume, ma_uint64 fadeMilliseconds);

	/** 반복 여부를 바꾼다. 끄면 지금 회차가 끝날 때 재생이 끝난다. */
	bool SetLooping(bool isLooping);

	/** 재생이 클립의 끝에 도달했으면 true를 반환한다. 반복 재생은 끝에 도달하지 않는다. */
	bool HasEnded() const;
	SoundID GetSoundID() const noexcept { return soundID; }

private:
	bool InitializeSound(ma_engine& engine, ma_uint32 soundFlags);

	/** 시작 전에 옵션을 적용한다. 볼륨을 먼저 정해야 원래 크기로 잠깐 들리지 않는다. */
	void ApplyPlayOptions(const SoundPlayOptions& options);

private:
	// 재생 인스턴스가 살아 있는 동안 클립의 PCM 데이터를 유지한다.
	std::shared_ptr<const AudioClip> clip;
	// AudioSystem이 이 재생을 찾을 때 쓰는 ID다.
	SoundID soundID;
	ma_audio_buffer buffer;
	ma_sound sound;
	bool isBufferInitialized = false;
	bool isSoundInitialized = false;
};
