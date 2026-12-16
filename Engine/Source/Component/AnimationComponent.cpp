#include "AnimationComponent.h"

#include "Animation/AnimationClip.h"
#include "AssetManager.h"
#include "Component/TransformComponent.h"
#include "GLTF/GLTFSceneNode.h"
#include "Core/Log.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <string_view>
#include <unordered_map>
#include <utility>

AnimationComponent::AnimationComponent()
{
	// 이동과 물리가 끝난 뒤의 값으로 포즈를 진행한다.
	primaryTick.canEverTick = true;
	primaryTick.tickGroup = TickGroup::PostPhysics;
}

void AnimationComponent::SetModel(std::shared_ptr<const Model> newModel)
{
	if (newModel == model) { return; }
	model = std::move(newModel);

	// 원래 자세는 모델 배치표의 부모 기준 값이다.
	restPose.clear();
	if (IsAssetUsable(model))
	{
		restPose.reserve(model->sceneNodes.size());
		for (const GLTFSceneNode& sceneNode : model->sceneNodes) { restPose.push_back(sceneNode.localTransform); }
	}
	pose = restPose;

	// 옛 모델의 노드 번호와 클립은 새 모델에서 뜻이 없으므로 비운다. 연결은 SetNodeTransforms로 다시 정한다.
	nodeTransforms.assign(restPose.size(), nullptr);
	clip = nullptr;
	clipNodes.clear();
	currentTime = 0.0f;
}

bool AnimationComponent::SetNodeTransforms(std::vector<TransformComponent*> newNodeTransforms)
{
	// 원래 자세가 모델의 노드 수만큼 있으므로 그 길이로 확인한다. 모델이 없으면 0이다.
	// 모델이 Missing이면 노드 수를 알 수 없다. 저장할 때 연결을 잃지 않도록 길이를 검사하지 않고 그대로 보관한다.
	const bool isModelMissing = model != nullptr && model->IsMissing();
	if (!isModelMissing && newNodeTransforms.size() != restPose.size()) { return false; }
	nodeTransforms.assign(newNodeTransforms.begin(), newNodeTransforms.end());
	return true;
}

std::vector<TransformComponent*> AnimationComponent::GetNodeTransforms() const
{
	std::vector<TransformComponent*> result;
	result.reserve(nodeTransforms.size());
	for (const WeakObjectPtr<TransformComponent>& node : nodeTransforms) { result.push_back(node.Get()); }
	return result;
}

void AnimationComponent::SetPose(std::vector<Transform> newPose)
{
	pose = std::move(newPose);
	ApplyPoseToNodes();
}

void AnimationComponent::ApplyPoseToNodes()
{
	// 객체로 만든 노드에만 쓴다. 두 목록 중 짧은 쪽까지만 쓰며, 뼈 노드(nullptr)는 포즈에만 남는다.
	for (std::size_t node = 0; node < pose.size() && node < nodeTransforms.size(); ++node)
	{
		if (TransformComponent* nodeTransform = nodeTransforms[node].Get()) { nodeTransform->SetTransform(pose[node]); }
	}
}

bool AnimationComponent::Play(std::shared_ptr<const AnimationClip> newClip, bool newLooping)
{
	// 쓸 수 없는 클립이면 아무것도 바꾸지 않는다.
	std::vector<std::size_t> newClipNodes;
	if (newClip != nullptr && !FindClipNodes(*newClip, newClipNodes)) { return false; }

	clip = std::move(newClip);
	clipNodes = std::move(newClipNodes);
	looping = newLooping;
	isTimeExternal = false;
	currentTime = 0.0f;

	// 새 클립은 원래 자세에서 시작한다. 멈춤(nullptr)은 지금 자세를 유지한다.
	if (clip == nullptr)
	{
		return true;
	}
	pose = restPose;
	ApplyPoseToNodes();
	return true;
}

bool AnimationComponent::SampleClip(std::shared_ptr<const AnimationClip> newClip, float clipTime)
{
	if (newClip == nullptr) { return false; }

	// 다른 클립으로 바뀌면 Play처럼 원래 자세에서 시작해, 앞 클립만 움직이던 노드가 남지 않게 한다.
	// 노드 번호는 클립이 바뀔 때만 찾는다. 쓸 수 없는 클립이면 아무것도 바꾸지 않는다.
	if (newClip != clip)
	{
		std::vector<std::size_t> newClipNodes;
		if (!FindClipNodes(*newClip, newClipNodes)) { return false; }
		clip = std::move(newClip);
		clipNodes = std::move(newClipNodes);
		pose = restPose;
		ApplyPoseToNodes();
	}
	isTimeExternal = true;
	currentTime = std::clamp(clipTime, 0.0f, clip->duration);
	ApplyClipPose();
	return true;
}

bool AnimationComponent::FindClipNodes(const AnimationClip& newClip, std::vector<std::size_t>& outNodes) const
{
	if (!IsAssetUsable(model)) { return false; }
	outNodes.clear();
	outNodes.reserve(newClip.tracks.size());

	// 어느 파일의 클립이든 트랙의 노드 이름으로 이 모델의 번호를 찾는다(Unreal의 Skeleton과 메시 대응표처럼 이름으로 한 번 연결).
	// 이름이 이 모델에 둘 이상이면 어느 노드인지 알 수 없어 NoNode로 둔다.
	std::unordered_map<std::string_view, std::size_t> nodesByName;
	nodesByName.reserve(model->sceneNodes.size());
	for (std::size_t node = 0; node < model->sceneNodes.size(); ++node)
	{
		const auto [entry, inserted] = nodesByName.try_emplace(model->sceneNodes[node].name, node);
		if (!inserted) { entry->second = NoNode; }
	}

	// 맞는 노드가 없는 트랙은 NoNode로 두어 재생 때 건너뛰고, 문제가 묻히지 않게 개수를 경고로 남긴다.
	std::size_t skippedTracks = 0;
	for (const AnimationNodeTrack& track : newClip.tracks)
	{
		const auto found = nodesByName.find(track.nodeName);
		const std::size_t node = found != nodesByName.end() ? found->second : NoNode;
		if (node == NoNode) { ++skippedTracks; }
		outNodes.push_back(node);
	}
	if (skippedTracks == newClip.tracks.size() && !newClip.tracks.empty()) { return false; }
	if (skippedTracks > 0)
	{
		Log::Write(LogLevel::Warning, "Animation", std::format("Clip {}: {} of {} tracks have no matching node in model {} and are skipped", newClip.GetName(), skippedTracks, newClip.tracks.size(), model->GetName()));
	}
	return true;
}

void AnimationComponent::Tick(float deltaTime)
{
	// 시각을 바깥에서 정하는 동안은 SampleClip이 이미 자세를 넣었다.
	if (clip == nullptr || isTimeExternal)
	{
		return;
	}

	// 반복하면 길이로 나눈 나머지로 처음부터 다시 돌고, 아니면 끝에서 멈춘다. 길이가 0인 클립은 나누지 않는다.
	currentTime += deltaTime;
	if (looping && clip->duration > 0.0f)
	{
		currentTime = std::fmod(currentTime, clip->duration);
	}
	else
	{
		currentTime = std::min(currentTime, clip->duration);
	}
	ApplyClipPose();
}

void AnimationComponent::ApplyClipPose()
{
	// 1) 클립 값을 포즈에 채운다. 노드 번호는 clipNodes에서 읽으며, 맞는 노드가 없는 트랙(NoNode)은 범위 검사에서 건너뛴다.
	for (std::size_t index = 0; index < clip->tracks.size() && index < clipNodes.size(); ++index)
	{
		const std::size_t node = clipNodes[index];
		if (node >= pose.size())
		{
			continue;
		}
		pose[node] = clip->tracks[index].curve.Sample(currentTime);
	}

	// 2) 트랙이 있는 노드만 노드 객체에 반영한다. 게임 코드가 다른 노드에 넣은 값은 덮어쓰지 않는다.
	for (const std::size_t node : clipNodes)
	{
		if (node >= pose.size() || node >= nodeTransforms.size())
		{
			continue;
		}
		if (TransformComponent* nodeTransform = nodeTransforms[node].Get()) { nodeTransform->SetTransform(pose[node]); }
	}
}
