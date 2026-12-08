#pragma once

#include "Audio/SoundID.h"
#include "Component.h"

#include <memory>
#include <vector>

class AudioClip;
class AudioSystem;

/** 소속 객체의 월드 위치에서 클립을 재생한다. 여러 번 재생하면 겹친다. */
class AudioComponent : public Component
{
public:
	AudioComponent();
	~AudioComponent() override;

	/** 다음 Play에서 쓸 클립을 지정한다. 재생 중인 소리는 바꾸지 않는다. */
	void SetClip(std::shared_ptr<const AudioClip> newClip);

	/** 볼륨 배율을 정한다. 1이 원래 크기다. 다음 Play와 재생 중인 소리에 바로 적용한다. 유한한 0 이상이 아니면 바꾸지 않고 false다. */
	bool SetVolume(float newVolume);
	float GetVolume() const noexcept { return volume; }

	/** 반복 재생 여부를 정한다. 다음 Play와 재생 중인 소리에 바로 적용한다. 끄면 재생 중인 소리는 지금 회차가 끝날 때 끝난다. */
	void SetLooping(bool newIsLooping);
	bool IsLooping() const noexcept { return isLooping; }

	/** 객체의 현재 월드 위치에서 3D로 재생한다. 재생 중인 소리는 그대로 두고 겹친다. 클립, AudioSystem, 소속이 없거나 객체가 꺼져 있거나 시작하지 못하면 false다. 객체가 꺼지면 재생은 모두 멈춘다. */
	bool Play();

	/** 이 컴포넌트가 시작한 재생을 모두 멈춘다. */
	void StopAll();

	/** 재생 중인 소리를 객체의 현재 월드 위치로 옮기고, 끝난 재생의 ID를 정리한다. */
	void Tick(float deltaTime) override;

private:
	/** 소속 World의 AudioSystem을 찾는다. 소속이 없거나 연결되지 않았으면 nullptr다. */
	AudioSystem* FindAudioSystem();

private:
	std::shared_ptr<const AudioClip> clip;
	// 이 컴포넌트가 재생하는 소리의 볼륨 배율이다.
	float volume = 1.0f;
	// true이면 Play한 소리가 StopAll 또는 컴포넌트 소멸 전까지 반복된다.
	bool isLooping = false;
	// 이 컴포넌트가 시작한 재생의 ID다. 끝난 재생의 ID도 정리 전까지 남는다.
	std::vector<SoundID> soundIDs;
};
