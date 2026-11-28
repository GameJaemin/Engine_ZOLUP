#pragma once

#include "Audio/SoundID.h"
#include "Component.h"

#include <memory>
#include <vector>

class AudioClip;

/** 소속 객체의 월드 위치에서 클립을 재생한다. 여러 번 재생하면 겹친다. */
class AudioComponent : public Component
{
public:
	AudioComponent();
	~AudioComponent() override;

	/** 다음 Play에서 쓸 클립을 지정한다. 재생 중인 소리는 바꾸지 않는다. */
	void SetClip(std::shared_ptr<const AudioClip> newClip);

	/** 객체의 현재 월드 위치에서 3D로 재생한다. 재생 중인 소리는 그대로 두고 겹친다. 클립, AudioSystem, 소속이 없거나 시작하지 못하면 false다. */
	bool Play();

	/** 이 컴포넌트가 시작한 재생을 모두 멈춘다. */
	void StopAll();

	/** 재생 중인 소리를 객체의 현재 월드 위치로 옮기고, 끝난 재생의 ID를 정리한다. */
	void Tick(float deltaTime) override;

private:
	std::shared_ptr<const AudioClip> clip;
	// 이 컴포넌트가 시작한 재생의 ID다. 끝난 재생의 ID도 정리 전까지 남는다.
	std::vector<SoundID> soundIDs;
};
