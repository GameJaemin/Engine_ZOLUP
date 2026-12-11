#pragma once

#include "Component/Component.h"
#include "Core/Math/Transform.h"

#include <memory>
#include <initializer_list>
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
	/**
	 * 레이어 클립을 기본 클립 위에 얹는다. 레이어 클립에 트랙이 있는 노드만 덮는다(촉수·가슴처럼 일부 뼈만 키가 든 클립).
	 * 다른 레이어 클립으로 바꾸거나 끌 때는 blendSeconds 동안 마지막 표시 포즈에서 섞는다.
	 */
	bool PlayLayer(std::string_view name, float blendSeconds = 0.1f, bool loop = true, float playbackRate = 1.0f);
	/**
	 * maskRoots에 적힌 뼈와 그 아래 뼈만 레이어 클립으로 덮는다(예: clavicle_l/r = 두 팔).
	 * 나머지(하체·몸통)는 기본 클립을 그대로 쓴다. 비어 있으면 PlayLayer와 같다.
	 * 같은 클립·같은 마스크가 이미 재생 중이면 처음부터 다시 틀지 않는다.
	 */
	bool PlayMaskedLayer(std::string_view name, std::initializer_list<std::string_view> maskRoots, float blendSeconds = 0.2f, bool loop = true, float playbackRate = 1.0f);
	void StopLayer(float blendSeconds = 0.1f);
	std::string_view GetLayerClipName() const;
	/** 레이어 재생 위치(초)를 직접 정한다. 속도 0과 함께 쓰면 그 자세로 고정된다. */
	void SetLayerTime(float seconds) { layerTime = seconds; }
	/** 레이어 클립의 재생 위치(클립 길이 단위). 레이어가 없으면 0이다. */
	float GetLayerCyclePosition() const;
	/** 기본 클립을 끝까지 1회 재생했는지. 반복 클립은 항상 false다. */
	bool IsFinished() const;
	bool IsLayerFinished() const;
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
	// 레이어
	std::shared_ptr<const AnimationClip> layer;
	std::vector<Transform> layerStart;
	std::vector<bool> layerFade; // 섞는 중인 노드(이전·현재 레이어 트랙의 합)
	float layerTime = 0.0f, layerBlendTime = 0.0f, layerBlendDuration = 0.0f, layerRate = 1.0f;
	bool layerLooping = true;
	std::vector<bool> layerMask; // 비어 있으면 레이어 트랙 전부
	bool LayerCovers(std::size_t node) const { return layerMask.empty() || (node < layerMask.size() && layerMask[node]); }
	void BeginLayerBlend(float blendSeconds);
};
