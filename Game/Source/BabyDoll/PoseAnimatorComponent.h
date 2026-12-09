#pragma once

#include "Component/Component.h"
#include "Core/Math/Transform.h"

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

class Model;
class AnimationClip;
class AnimationComponent;

/** 같은 모델의 임의 클립을 교차 재생한다. AI 상태와 클립 이름은 호출자가 연결한다. */
class PoseAnimatorComponent final : public Component
{
public:
	bool Initialize(std::shared_ptr<const Model> source, AnimationComponent& output);
	bool Play(std::string_view name, float blendSeconds = 0.18f, bool loop = true, bool synchronizePhase = false, bool restart = false);
	void Step(float deltaTime, float playbackRate = 1.0f);
	std::string_view GetClipName() const;
	/** 이름이 같은 클립의 길이(초). 없으면 0이다. */
	float GetClipDuration(std::string_view name) const;
	/** 현재 클립 길이(초). 클립이 없으면 0이다. */
	float GetCurrentClipDuration() const;
	/** 반복 횟수를 포함한 재생 위치(클립 길이 단위). 1.5는 두 번째 반복의 중간이다. */
	float GetCyclePosition() const;
	/** 반복 위치를 직접 맞춘다. 걸음 표시가 왼발/오른발 반주기를 고를 때 쓴다. */
	void SetCyclePosition(float cycles);
	bool TryGetNodeWorldPosition(std::string_view name, Vector3& position) const;
	std::optional<float> RootMotionProgress(std::string_view name, float normalizedTime) const;
	void SetRootMotionInPlace(bool value) { rootMotionInPlace = value; }
	void SetPlaying(bool newPlaying) { playing = newPlaying; }

private:
	std::shared_ptr<const Model> model;
	std::shared_ptr<const AnimationClip> clip;
	AnimationComponent* target = nullptr;
	std::vector<Transform> rest;
	std::vector<Transform> pose;
	std::vector<Transform> transitionStart;
	float time = 0.0f;
	float blendTime = 0.0f;
	float blendDuration = 0.18f;
	bool looping = true;
	bool playing = true;
	bool rootMotionInPlace = false;
	std::optional<std::size_t> rootNode;
};
