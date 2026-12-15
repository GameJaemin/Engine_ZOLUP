#pragma once

#include "Audio/SoundAttenuation.h"
#include "Audio/SoundID.h"
#include "Component.h"

#include <memory>
#include <optional>

class AudioClip;
class AudioSystem;

/** 소속 객체의 월드 위치에서 클립 하나를 재생하고 객체를 따라간다. 다시 재생하면 처음부터 다시 시작한다. */
class AudioComponent : public Component
{
public:
	AudioComponent();
	~AudioComponent() override;

	/** 다음 Play에서 쓸 클립을 지정한다. 재생 중인 소리는 바꾸지 않는다. */
	void SetClip(std::shared_ptr<const AudioClip> newClip);
	const std::shared_ptr<const AudioClip>& GetClip() const noexcept { return clip; }

	/** 볼륨 배율을 정한다. 1이 원래 크기다. 다음 Play와 재생 중인 소리에 바로 적용한다. 유한한 0 이상이 아니면 바꾸지 않고 false다. */
	bool SetVolume(float newVolume);
	float GetVolume() const noexcept { return volume; }

	/** 반복 재생 여부를 정한다. 다음 Play와 재생 중인 소리에 바로 적용한다. 끄면 재생 중인 소리는 지금 회차가 끝날 때 끝난다. */
	void SetLooping(bool newIsLooping);
	bool IsLooping() const noexcept { return isLooping; }

	/** 재생 속도 배율을 정한다. 1이 원래 속도다. 다음 Play부터 적용한다. 유한한 0 초과가 아니면 바꾸지 않고 false다. */
	bool SetPitch(float newPitch);
	float GetPitch() const noexcept { return pitch; }

	/** 거리 감쇠를 정한다. 다음 Play부터 적용한다. AudioSystem::IsValidAttenuation을 통과하지 않으면 바꾸지 않고 false다. */
	bool SetAttenuation(const SoundAttenuation& newAttenuation);
	const SoundAttenuation& GetAttenuation() const noexcept { return attenuation; }

	/** 켜면 플레이를 시작할 때(BeginPlay) 한 번 Play한다. 꺼진 객체는 켜져서 BeginPlay를 받을 때 재생한다. */
	void SetAutoPlay(bool newAutoPlay) { autoPlay = newAutoPlay; }
	bool IsAutoPlay() const noexcept { return autoPlay; }

	/** autoPlay면 Play한다. */
	void BeginPlay() override;

	/**
	 * 객체의 현재 월드 위치에서 3D로 재생한다. 재생 중이면 멈추고 처음부터 다시 시작한다. 객체가 꺼지면 재생은 멈춘다.
	 * 클립, AudioSystem, 소속이 없거나 객체가 꺼져 있거나 시작하지 못하면 false이며, 이때도 이전 재생은 멈춘다.
	 * 겹쳐야 하는 짧은 소리는 AudioSystem::PlaySoundAtLocation을 쓴다.
	 */
	bool Play();

	/** 현재 소속 객체의 월드 위치에서 짧은 소리를 한 번 재생한다. 이 소리는 재생 중에 객체를 따라가지 않는다. */
	bool PlayOneShotAtOwnerLocation();

	/** 재생을 멈춘다. 재생 중이 아니면 아무것도 하지 않는다. */
	void Stop();

	/** 재생이 끝나지 않았으면 true다. World 일시정지로 멈춘 재생도 true다. */
	bool IsPlaying() const;

	/** 재생 중인 소리를 객체의 현재 월드 위치로 옮기고, 끝난 재생을 비운다. */
	void Tick(float deltaTime) override;

private:
	/** 소속 World의 AudioSystem을 찾는다. 소속이 없거나 연결되지 않았으면 nullptr다. */
	AudioSystem* FindAudioSystem();

private:
	std::shared_ptr<const AudioClip> clip;
	// 이 컴포넌트가 재생하는 소리의 볼륨 배율이다.
	float volume = 1.0f;
	// true이면 Play한 소리가 Stop, 다음 Play 또는 컴포넌트 소멸 전까지 반복된다.
	bool isLooping = false;
	// 재생 속도 배율이다. 1이 원래 속도다.
	float pitch = 1.0f;
	// 거리 감쇠다. 기본값은 최대 거리 없음(무음이 되지 않음)이다.
	SoundAttenuation attenuation;
	// true이면 BeginPlay에서 한 번 재생한다.
	bool autoPlay = false;
	// 이 컴포넌트가 시작한 재생이다. 끝났으면 Tick이 비운다.
	std::optional<SoundID> soundID;
};
