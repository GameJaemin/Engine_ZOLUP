#include "PoseAnimatorComponent.h"

#include "Animation/AnimationClip.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Quaternion.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"

#include <algorithm>
#include <cmath>
#include <utility>

bool PoseAnimatorComponent::Initialize(std::shared_ptr<const Model> source, AnimationComponent& output)
{
	if (!source || source->animations.empty()) { return false; }
	model = std::move(source);
	target = &output;
	target->Play(nullptr, false);
	rest.clear(); rootNode.reset();
	for (const GLTFSceneNode& node : model->sceneNodes) { rest.push_back(node.localTransform); }
	for (std::size_t i=0;i<model->sceneNodes.size();++i)
		if (model->sceneNodes[i].name=="root") { rootNode=i; break; }
	pose = transitionStart = layerStart = rest;
	layer.reset(); layerFade.assign(rest.size(), false); layerBlendDuration = 0.0f;
	return true;
}

void PoseAnimatorComponent::BeginLayerBlend(float blendSeconds)
{
	// 직전에 화면에 낸 포즈에서 출발한다. 이전 레이어 노드와 새 레이어 노드를 모두 섞는다.
	layerStart = pose;
	layerFade.assign(pose.size(), false);
	if (layer) for (const AnimationNodeTrack& track : layer->tracks) if (track.node < layerFade.size() && LayerCovers(track.node)) layerFade[track.node] = true;
	layerBlendTime = 0.0f;
	layerBlendDuration = blendSeconds;
}

bool PoseAnimatorComponent::PlayLayer(std::string_view name, float blendSeconds, bool loop, float playbackRate)
{
	if (!model) { return false; }
	for (const std::shared_ptr<const AnimationClip>& candidate : model->animations)
	{
		if (candidate->GetName() != name) { continue; }
		BeginLayerBlend(blendSeconds);
		layer = candidate;
		layerMask.clear();
		for (const AnimationNodeTrack& track : layer->tracks) if (track.node < layerFade.size()) layerFade[track.node] = true;
		layerTime = 0.0f;
		layerLooping = loop;
		layerRate = playbackRate;
		return true;
	}
	return false;
}

bool PoseAnimatorComponent::PlayMaskedLayer(std::string_view name, std::initializer_list<std::string_view> maskRoots, float blendSeconds, bool loop, float playbackRate)
{
	if (!model) { return false; }
	std::vector<bool> mask(model->sceneNodes.size(), false);
	for (std::size_t i = 0; i < model->sceneNodes.size(); ++i)
		for (std::optional<std::size_t> node = i; node; node = model->sceneNodes[*node].parent)
			if (std::find(maskRoots.begin(), maskRoots.end(), model->sceneNodes[*node].name) != maskRoots.end()) { mask[i] = true; break; }
	if (maskRoots.size() == 0) { mask.clear(); }
	if (layer && layer->GetName() == name && layerMask == mask && layerLooping == loop) { layerRate = playbackRate; return true; }
	const auto previous = layer;
	if (!PlayLayer(name, blendSeconds, loop, playbackRate)) { return false; }
	layerMask = std::move(mask);
	// 섞는 노드 = 이전 레이어가 덮던 노드 + 새 마스크 안의 레이어 트랙
	layerFade.assign(pose.size(), false);
	if (previous) for (const AnimationNodeTrack& track : previous->tracks) if (track.node < layerFade.size()) layerFade[track.node] = true;
	for (const AnimationNodeTrack& track : layer->tracks) if (track.node < layerFade.size() && LayerCovers(track.node)) layerFade[track.node] = true;
	return true;
}

void PoseAnimatorComponent::StopLayer(float blendSeconds)
{
	if (!layer) { return; }
	BeginLayerBlend(blendSeconds);
	layer.reset();
}

std::string_view PoseAnimatorComponent::GetLayerClipName() const { return layer ? layer->GetName() : std::string_view{}; }

float PoseAnimatorComponent::GetLayerCyclePosition() const
{
	return layer && layer->duration > 0.0f ? layerTime / layer->duration : 0.0f;
}

bool PoseAnimatorComponent::IsFinished() const { return clip && !looping && time >= clip->duration; }

bool PoseAnimatorComponent::IsLayerFinished() const { return layer && !layerLooping && layerTime >= layer->duration; }

bool PoseAnimatorComponent::Play(std::string_view name, float blendSeconds, bool loop, bool synchronizePhase, bool restart)
{
	if (!restart && clip && clip->GetName() == name && loop == looping) { return true; }
	for (const std::shared_ptr<const AnimationClip>& candidate : model->animations)
	{
		if (candidate->GetName() != name) { continue; }
		const float phase = synchronizePhase && clip && clip->duration > 0.0f ? std::fmod(time, clip->duration) / clip->duration : 0.0f;
		transitionStart = pose;
		clip = candidate;
		time = phase * clip->duration;
		blendTime = 0.0f;
		blendDuration = blendSeconds;
		looping = loop;
		return true;
	}
	return false;
}

void PoseAnimatorComponent::Step(float deltaTime, float playbackRate)
{
	if (!target || !clip) { return; }
	if (playing) { time += deltaTime * playbackRate; blendTime += deltaTime; }
	const float sampleTime = looping && clip->duration > 0.0f ? std::fmod(time, clip->duration) : (std::min)(time, clip->duration);
	pose = rest;
	for (const AnimationNodeTrack& track : clip->tracks) { pose[track.node] = track.curve.Sample(sampleTime); }
	const float alpha = blendDuration > 0.0f ? std::clamp(blendTime / blendDuration, 0.0f, 1.0f) : 1.0f;
	for (std::size_t node = 0; node < pose.size(); ++node)
	{
		pose[node].position = Vector3::Lerp(transitionStart[node].position, pose[node].position, alpha);
		pose[node].rotation = Quaternion::Slerp(transitionStart[node].rotation, pose[node].rotation, alpha);
		pose[node].scale = Vector3::Lerp(transitionStart[node].scale, pose[node].scale, alpha);
	}
	// 원본 bind pose는 rest에 보존하고 최종 포즈 쓰기는 이 어댑터로 제한한다.
	// The game applies extracted root travel to its collision body. Do not
	// also translate the rendered skeleton and move it twice.
	if (layer)
	{
		if (playing) { layerTime += deltaTime * layerRate; }
		const float layerSample = layerLooping && layer->duration > 0.0f ? std::fmod(layerTime, layer->duration) : (std::min)(layerTime, layer->duration);
		for (const AnimationNodeTrack& track : layer->tracks) { if (LayerCovers(track.node)) pose[track.node] = track.curve.Sample(layerSample); }
	}
	if (playing) { layerBlendTime += deltaTime; }
	const float layerAlpha = layerBlendDuration > 0.0f ? std::clamp(layerBlendTime / layerBlendDuration, 0.0f, 1.0f) : 1.0f;
	if (layerAlpha < 1.0f)
	{
		for (std::size_t node = 0; node < pose.size(); ++node)
		{
			if (!layerFade[node]) { continue; }
			pose[node].position = Vector3::Lerp(layerStart[node].position, pose[node].position, layerAlpha);
			pose[node].rotation = Quaternion::Slerp(layerStart[node].rotation, pose[node].rotation, layerAlpha);
			pose[node].scale = Vector3::Lerp(layerStart[node].scale, pose[node].scale, layerAlpha);
		}
	}
	if (rootMotionInPlace && rootNode) pose[*rootNode].position=rest[*rootNode].position;
	target->SetPose(pose);
}

std::optional<float> PoseAnimatorComponent::RootMotionProgress(std::string_view name, float normalizedTime) const
{
	if (!model || !rootNode || !std::isfinite(normalizedTime)) return {};
	for (const auto& animation : model->animations)
	{
		if (animation->GetName()!=name || animation->duration<=0) continue;
		for (const auto& track : animation->tracks)
		{
			if (track.node!=*rootNode || track.curve.values.empty()) continue;
			const auto start=track.curve.Sample(0).position;
			const auto travel=track.curve.Sample(animation->duration).position-start;
			const float length2=travel.Dot(travel);
			if (length2<.0001f) return {};
			const auto now=track.curve.Sample(std::clamp(normalizedTime,0.f,1.f)*animation->duration).position-start;
			return std::clamp(now.Dot(travel)/length2,0.f,1.f);
		}
	}
	return {};
}

float PoseAnimatorComponent::GetClipDuration(std::string_view name) const
{
	if (!model) { return 0.0f; }
	for (const std::shared_ptr<const AnimationClip>& candidate : model->animations)
		if (candidate->GetName() == name) { return candidate->duration; }
	return 0.0f;
}

std::string_view PoseAnimatorComponent::GetClipName() const { return clip ? clip->GetName() : std::string_view{}; }

float PoseAnimatorComponent::GetCurrentClipDuration() const { return clip ? clip->duration : 0.0f; }

float PoseAnimatorComponent::GetCyclePosition() const
{
	return clip && clip->duration > 0.0f ? time / clip->duration : 0.0f;
}

void PoseAnimatorComponent::SetCyclePosition(float cycles)
{
	if (clip && clip->duration > 0.0f && std::isfinite(cycles)) { time = cycles * clip->duration; }
}

bool PoseAnimatorComponent::TryGetNodeWorldPosition(std::string_view name, Vector3& position) const
{
	if (!model || !GetGameObject()) { return false; }
	for (std::size_t index = 0; index < pose.size(); ++index)
	{
		if (model->sceneNodes[index].name != name) { continue; }
		Matrix4x4 matrix = pose[index].ToMatrix();
		std::optional<std::size_t> parent = model->sceneNodes[index].parent;
		while (parent)
		{
			matrix = matrix * pose[*parent].ToMatrix();
			parent = model->sceneNodes[*parent].parent;
		}
		matrix = matrix * GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix();
		position = { matrix.m[3][0], matrix.m[3][1], matrix.m[3][2] };
		return true;
	}
	return false;
}
