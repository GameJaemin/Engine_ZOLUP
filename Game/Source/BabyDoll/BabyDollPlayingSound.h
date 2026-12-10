#pragma once

#include "Audio/SoundID.h"

#include <miniaudio.h>

#include <memory>

class AudioClip;
struct BabyDollPlaybackOptions;
struct Vector3;

class BabyDollPlayingSound
{
public:
	BabyDollPlayingSound(std::shared_ptr<const AudioClip> newClip, SoundID newSoundID);
	~BabyDollPlayingSound();

	BabyDollPlayingSound(const BabyDollPlayingSound&) = delete;
	BabyDollPlayingSound& operator=(const BabyDollPlayingSound&) = delete;
	BabyDollPlayingSound(BabyDollPlayingSound&&) = delete;
	BabyDollPlayingSound& operator=(BabyDollPlayingSound&&) = delete;

	/** 공간 효과 없이 한 번 재생한다. 실패한 인스턴스는 소멸할 때 정리한다. */
	bool Start(ma_engine& engine, const BabyDollPlaybackOptions& options);

	/** miniaudio 좌표계의 위치(m)에서 한 번 재생한다. 거리 감쇠는 minDistanceMeters를 넘으면 시작한다. 실패한 인스턴스는 소멸할 때 정리한다. */
	bool Start(ma_engine& engine, const Vector3& audioPosition, float minDistanceMeters, const BabyDollPlaybackOptions& options);

	/** 초기화된 소리의 위치를 바꾼다. 위치는 miniaudio 좌표계의 미터 단위다. */
	bool SetPosition(const Vector3& audioPosition);
	/** 절대 음량을 fadeSeconds 초 동안 부드럽게 바꾼다. */
	bool SetVolume(float volume, float fadeSeconds);

	/** 재생이 클립의 끝에 도달했으면 true를 반환한다. */
	bool HasEnded() const;
	SoundID GetSoundID() const noexcept { return soundID; }

private:
	bool InitializeSound(ma_engine& engine, ma_uint32 soundFlags);
	/** 시작 전에만 부른다. 이후의 SetVolume 페이드가 이 볼륨에서 시작한다. */
	void SetStartVolume(float volume);

private:
	// 재생 인스턴스가 살아 있는 동안 클립의 PCM 데이터를 유지한다.
	std::shared_ptr<const AudioClip> clip;
	// BabyDollAudioSystem이 이 재생을 찾을 때 쓰는 ID다.
	SoundID soundID;
	ma_audio_buffer buffer;
	ma_sound sound;
	bool isBufferInitialized = false;
	bool isSoundInitialized = false;
};
