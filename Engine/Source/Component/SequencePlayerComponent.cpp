#include "SequencePlayerComponent.h"

#include "Animation/AnimationClip.h"
#include "Animation/Sequence.h"
#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "Prefab/Prefab.h"
#include "World.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <iterator>
#include <string>
#include <utility>

namespace
{
	/** time 이하인 마지막 키의 값을 준다. 첫 키보다 앞이거나 키가 없으면 비어 있다. */
	std::optional<bool> SampleBoolKeys(const std::vector<SequenceBoolKey>& keys, float time)
	{
		const auto next = std::ranges::upper_bound(keys, time, {}, &SequenceBoolKey::time);
		if (next == keys.begin()) { return std::nullopt; }
		return std::prev(next)->value;
	}

	/** Unreal 구간 규칙으로 시퀀스 시각을 클립 시각으로 바꾼다. 반복이면 잘라 낸 범위를 돌고, 아니면 범위 끝에서 멈춘다. 거꾸로면 그 결과를 범위 안에서 뒤집는다. */
	float ToClipTime(const SequenceAnimationSection& section, float clipDuration, float time)
	{
		const float range = clipDuration - section.clipStartOffset - section.clipEndOffset;
		if (range <= 0.0f) { return section.clipStartOffset; }

		float local = (time - section.start) * section.playRate;
		local = section.looping ? std::fmod(local, range) : std::min(local, range);
		if (section.reverse) { local = range - local; }
		return section.clipStartOffset + local;
	}

	/** base에 key를 상대값으로 더한 Transform을 준다. 위치는 더하고, 회전은 base 뒤에 key를 부모 기준으로 이어 돌리고, 크기는 축마다 곱한다. */
	Transform ApplyRelative(const Transform& base, const Transform& key)
	{
		Transform result;
		result.position = base.position + key.position;
		// 행 벡터 규칙이라 왼쪽 행렬이 먼저 적용된다.
		result.rotation = Quaternion::CreateFromRotationMatrix(Matrix4x4::CreateFromQuaternion(base.rotation) * Matrix4x4::CreateFromQuaternion(key.rotation));
		result.scale = { base.scale.x * key.scale.x, base.scale.y * key.scale.y, base.scale.z * key.scale.z };
		return result;
	}
}

SequencePlayerComponent::SequencePlayerComponent()
{
	// 물리와 AnimationComponent(PostPhysics)보다 먼저 이번 프레임 값을 정한다.
	primaryTick.canEverTick = true;
	primaryTick.tickGroup = TickGroup::PrePhysics;
}

void SequencePlayerComponent::SetSequence(std::shared_ptr<const Sequence> newSequence)
{
	if (newSequence == sequence) { return; }
	Stop();
	sequence = std::move(newSequence);

	// 옛 시퀀스의 슬롯 번호는 새 시퀀스에서 뜻이 없으므로 비운다. 연결은 SetBindings로 다시 정한다.
	const std::size_t slotCount = IsAssetUsable(sequence.get()) ? sequence->data.bindings.size() : 0;
	bindings.assign(slotCount, nullptr);
	bindingOverrides.assign(slotCount, std::nullopt);
	relativeBases.assign(slotCount, std::nullopt);
	floatFields.clear();
	animationTargets.clear();
	cameraCutSlots.clear();
	currentTime = 0.0f;
}

bool SequencePlayerComponent::SetBindings(std::vector<TransformComponent*> newBindings)
{
	// 시퀀스가 Missing이면 슬롯 수를 알 수 없다. 저장할 때 연결을 잃지 않도록 길이를 검사하지 않고 그대로 보관한다.
	const bool isSequenceMissing = sequence != nullptr && sequence->IsMissing();
	const std::size_t slotCount = IsAssetUsable(sequence.get()) ? sequence->data.bindings.size() : 0;
	if (!isSequenceMissing && newBindings.size() != slotCount) { return false; }
	bindings.assign(newBindings.begin(), newBindings.end());
	// 다른 객체를 연결했을 수 있으므로 기준값은 다음 Play가 다시 채운다.
	relativeBases.assign(bindings.size(), std::nullopt);
	return true;
}

bool SequencePlayerComponent::SetBindingOverride(std::string_view slot, TransformComponent* object)
{
	if (playing || IsHoldingLastFrame() || object == nullptr || !IsAssetUsable(sequence.get())) { return false; }
	const std::vector<SequenceBinding>& slots = sequence->data.bindings;
	const auto found = std::ranges::find(slots, slot, &SequenceBinding::slot);
	if (found == slots.end()) { return false; }

	const std::size_t index = static_cast<std::size_t>(std::distance(slots.begin(), found));
	bindingOverrides.resize(slots.size());
	bindingOverrides[index] = WeakObjectPtr<TransformComponent>(object);
	// 앞 재생에서 이 슬롯에 만든 객체는 더 쓰지 않는다. Relative 기준값은 새 대상으로 다음 Play가 다시 채운다.
	if (index < spawnedObjects.size())
	{
		if (TransformComponent* spawned = spawnedObjects[index].Get())
		{
			GameObject* spawnedObject = spawned->GetGameObject();
			spawnedObject->GetWorld().DestroyGameObject(spawnedObject);
		}
		spawnedObjects[index] = nullptr;
	}
	relativeBases[index].reset();
	return true;
}

bool SequencePlayerComponent::ResetBindingOverrides()
{
	if (playing || IsHoldingLastFrame()) { return false; }
	for (std::size_t slot = 0; slot < bindingOverrides.size(); ++slot)
	{
		if (!bindingOverrides[slot].has_value()) { continue; }
		bindingOverrides[slot].reset();
		// 원래 대상(생성 또는 연결)으로 돌아가므로 기준값을 다시 채운다.
		if (slot < relativeBases.size()) { relativeBases[slot].reset(); }
	}
	return true;
}

AnimationComponent* SequencePlayerComponent::FindAnimationTarget(GameObject& object)
{
	if (AnimationComponent* animation = object.GetComponent<AnimationComponent>()) { return animation; }
	for (GameObject* child : object.GetChildren())
	{
		if (AnimationComponent* animation = FindAnimationTarget(*child)) { return animation; }
	}
	return nullptr;
}

std::vector<TransformComponent*> SequencePlayerComponent::GetBindings() const
{
	std::vector<TransformComponent*> result;
	result.reserve(bindings.size());
	for (const WeakObjectPtr<TransformComponent>& binding : bindings) { result.push_back(binding.Get()); }
	return result;
}

bool SequencePlayerComponent::Play(bool holdLastFrame)
{
	if (!IsAssetUsable(sequence.get()))
	{
		Log::Write(LogLevel::Warning, "SequencePlayerComponent", "재생할 시퀀스가 없거나 Missing이다.");
		return false;
	}

	// 재생 중에 다시 부르면 앞 재생이 숨긴 값을 원래 값으로 기억하지 않게 먼저 되돌린다.
	RestoreHidden();

	// 실수 트랙의 타입과 필드는 재생 중 바뀌지 않으므로 여기서 한 번만 찾는다.
	const SequenceData& data = sequence->data;
	floatFields.assign(data.bindings.size(), {});
	animationTargets.assign(data.bindings.size(), nullptr);
	// 아래에서 슬롯 대상을 찾으므로 먼저 만든다. 만들지 못한 칸은 SpawnObjects가 알린다.
	SpawnObjects();
	std::string emptySlots;
	for (std::size_t slot = 0; slot < data.bindings.size(); ++slot)
	{
		const SequenceBinding& binding = data.bindings[slot];
		TransformComponent* target = GetSlotTarget(slot);
		const bool overridden = slot < bindingOverrides.size() && bindingOverrides[slot].has_value();
		if (target == nullptr && (binding.spawn.empty() || overridden)) { emptySlots += std::format("{}'{}'", emptySlots.empty() ? "" : ", ", binding.slot); }
		else if (target != nullptr && binding.transformBlend == SequenceTransformBlend::Relative && !relativeBases[slot].has_value()) { relativeBases[slot] = target->GetTransform(); }
		if (target != nullptr && !binding.visibleKeys.empty()) { hiddenBases.push_back({ WeakObjectPtr<TransformComponent>(target), target->GetGameObject()->IsHiddenInGameSelf() }); }

		floatFields[slot].resize(binding.floats.size());
		for (std::size_t track = 0; track < binding.floats.size(); ++track)
		{
			const SequenceFloatTrack& floatTrack = binding.floats[track];
			if (FindComponentFloatField(floatTrack.targetComponent, floatTrack.targetField, floatFields[slot][track]) != ComponentFloatFieldError::None)
			{
				Log::Write(LogLevel::Warning, "SequencePlayerComponent", std::format("슬롯 '{}'의 실수 트랙 {}.{}을 등록부에서 찾지 못해 건너뛴다.", binding.slot, floatTrack.targetComponent, floatTrack.targetField));
			}
		}

		// 애니메이션 대상은 재생 중 바뀌지 않으므로 여기서 한 번만 찾는다. 클립은 LoadSequence가 불러 두었다. 빈 슬롯은 위에서 이미 알렸다.
		if (binding.animationSections.empty() || target == nullptr) { continue; }
		AnimationComponent* animation = FindAnimationTarget(*target->GetGameObject());
		if (animation == nullptr)
		{
			Log::Write(LogLevel::Warning, "SequencePlayerComponent", std::format("슬롯 '{}'에 AnimationComponent가 없어 애니메이션 구간을 건너뛴다.", binding.slot));
			continue;
		}
		animationTargets[slot] = animation;
	}
	if (!emptySlots.empty()) { Log::Write(LogLevel::Warning, "SequencePlayerComponent", "연결하지 않은 슬롯은 건너뛴다: " + emptySlots); }

	// 파일 읽기에서 컷 슬롯이 bindings에 있는지 이미 검사했다.
	cameraCutSlots.clear();
	for (const SequenceCameraCut& cut : data.cameraCuts)
	{
		const auto found = std::ranges::find(data.bindings, cut.slot, &SequenceBinding::slot);
		cameraCutSlots.push_back(static_cast<std::size_t>(std::distance(data.bindings.begin(), found)));
	}
	// 재생 중에 Play를 다시 부른 경우 앞 재생의 요청을 뺀다.
	ReleaseCameraCut();

	hasReportedProblem = false;
	this->holdLastFrame = holdLastFrame;
	playing = true;
	currentTime = 0.0f;
	Evaluate(currentTime);
	return true;
}

void SequencePlayerComponent::Stop()
{
	playing = false;
	holdLastFrame = false;
	ReleaseCameraCut();
	RestoreHidden();
	DestroySpawnedObjects();
}

void SequencePlayerComponent::GoToEnd()
{
	// 이미 끝까지 간 뒤 멈춰 있으면 다시 적용하지 않는다.
	if (!playing && IsAssetUsable(sequence.get()) && currentTime >= sequence->data.duration) { return; }
	// 재생 전이면 Play가 필드, 애니메이션 대상, 컷 슬롯을 먼저 찾는다. 시퀀스가 없으면 Play가 경고하고 false를 준다.
	if (!playing && !Play()) { return; }

	currentTime = sequence->data.duration;
	FinishPlayback();
}

void SequencePlayerComponent::BeginPlay()
{
	Component::BeginPlay();
	if (autoPlay) { Play(); }
}

void SequencePlayerComponent::EndPlay()
{
	Stop();
	Component::EndPlay();
}

void SequencePlayerComponent::Tick(float deltaTime)
{
	// 재생 중에 시퀀스를 바꾸면 SetSequence가 재생을 멈추므로, 여기서는 Play가 확인한 시퀀스다.
	if (!playing) { return; }

	const float duration = sequence->data.duration;
	currentTime = std::min(currentTime + deltaTime, duration);
	if (currentTime >= duration) { FinishPlayback(); }
	else { Evaluate(currentTime); }
}

void SequencePlayerComponent::FinishPlayback()
{
	Evaluate(currentTime);
	if (holdLastFrame) { playing = false; }
	else { Stop(); }
}

void SequencePlayerComponent::Evaluate(float time)
{
	const SequenceData& data = sequence->data;
	for (std::size_t slot = 0; slot < bindings.size(); ++slot)
	{
		TransformComponent* target = GetSlotTarget(slot);
		GameObject* owner = target != nullptr ? target->GetGameObject() : nullptr;
		if (owner == nullptr) { continue; }
		const SequenceBinding& binding = data.bindings[slot];

		// 켜고 끄기를 먼저 적용한다. 카메라 컷이 같은 프레임에 켠 카메라를 쓸 수 있게 한다.
		if (const std::optional<bool> active = SampleBoolKeys(binding.activeKeys, time)) { owner->SetActive(*active); }
		if (const std::optional<bool> visible = SampleBoolKeys(binding.visibleKeys, time)) { owner->SetHiddenInGame(!*visible); }
		if (binding.transform.has_value())
		{
			const Transform key = binding.transform->Sample(time);
			const bool isRelative = binding.transformBlend == SequenceTransformBlend::Relative && relativeBases[slot].has_value();
			target->SetTransform(isRelative ? ApplyRelative(*relativeBases[slot], key) : key);
		}

		for (std::size_t track = 0; track < binding.floats.size(); ++track)
		{
			const ComponentFloatField& field = floatFields[slot][track];
			if (field.type == nullptr) { continue; }

			// 대상 컴포넌트가 플레이 중에 지워질 수 있어 포인터를 보관하지 않고 매번 찾는다.
			Component* component = FindComponentOfType(*owner, *field.type, nullptr);
			if (component == nullptr)
			{
				ReportProblem(std::format("슬롯 '{}' 객체에 {} 컴포넌트가 없다.", binding.slot, binding.floats[track].targetComponent));
				continue;
			}
			if (!SetComponentFloatField(*component, *field.field, binding.floats[track].curve.Sample(time)))
			{
				ReportProblem(std::format("슬롯 '{}'의 {}.{}이 값을 거부했다.", binding.slot, binding.floats[track].targetComponent, binding.floats[track].targetField));
			}
		}

		ApplyAnimationSection(slot, time);
	}

	// 슬롯 반복 뒤라 같은 프레임에 켜진 카메라 객체를 쓸 수 있다.
	// 컷 끝은 범위 밖이다. 마지막 프레임을 유지할 때는 끝 바로 전 시각으로 컷을 고른다.
	const float cameraTime = holdLastFrame && time == data.duration && time > 0.0f
		? std::nextafter(time, 0.0f)
		: time;
	ApplyCameraCut(cameraTime);
}

void SequencePlayerComponent::ApplyCameraCut(float time)
{
	const std::vector<SequenceCameraCut>& cuts = sequence->data.cameraCuts;
	// start <= time < end인 컷이다. end는 다음 컷의 start와 같을 수 있어 포함하지 않는다.
	const auto next = std::ranges::upper_bound(cuts, time, {}, &SequenceCameraCut::start);
	std::size_t cut = NoCameraCut;
	if (next != cuts.begin() && time < std::prev(next)->end) { cut = static_cast<std::size_t>(std::distance(cuts.begin(), next) - 1); }
	if (cut == activeCameraCut) { return; }

	ReleaseCameraCut();
	if (cut == NoCameraCut) { return; }

	// 카메라가 없어도 기록해 같은 컷 동안 매 프레임 다시 찾지 않는다.
	activeCameraCut = cut;
	TransformComponent* target = GetSlotTarget(cameraCutSlots[cut]);
	// 빈 슬롯 경고는 Play가 이미 남겼다.
	if (target == nullptr) { return; }
	CameraComponent* camera = target->GetGameObject()->GetComponent<CameraComponent>();
	if (camera == nullptr || !GetGameObject()->GetWorld().PushCamera(this, camera))
	{
		ReportProblem(std::format("카메라 컷 슬롯 '{}' 객체에 쓸 수 있는 CameraComponent가 없다.", cuts[cut].slot));
	}
}

void SequencePlayerComponent::ApplyAnimationSection(std::size_t slot, float time)
{
	const std::vector<SequenceAnimationSection>& sections = sequence->data.bindings[slot].animationSections;
	// start <= time <= end인 구간이다. 이어진 구간의 경계에서는 upper_bound가 뒤 구간을 고르고, 마지막 프레임은 끝 자세를 쓴다.
	const auto next = std::ranges::upper_bound(sections, time, {}, &SequenceAnimationSection::start);
	// 구간 밖에서는 지금 자세를 둔다.
	if (next == sections.begin() || time > std::prev(next)->end) { return; }

	const std::size_t index = static_cast<std::size_t>(std::distance(sections.begin(), next) - 1);
	// 클립을 불러오지 못한 구간은 LoadSequence가 이미 경고했다.
	const std::shared_ptr<const AnimationClip>& clip = sections[index].clipAsset;
	if (clip == nullptr) { return; }

	AnimationComponent* target = animationTargets[slot].Get();
	if (target == nullptr || !target->SampleClip(clip, ToClipTime(sections[index], clip->duration, time)))
	{
		ReportProblem(std::format("슬롯 '{}'의 애니메이션 구간을 적용하지 못했다(클립에 맞는 노드가 없거나, AnimationComponent가 지워졌거나 모델이 바뀜).", sequence->data.bindings[slot].slot));
	}
}

void SequencePlayerComponent::ReleaseCameraCut()
{
	// 요청을 넣은 적이 있을 때만 World에 접근하므로 객체에 붙기 전에 불려도 된다.
	if (activeCameraCut == NoCameraCut) { return; }

	activeCameraCut = NoCameraCut;
	GetGameObject()->GetWorld().RemoveCameras(this);
}

void SequencePlayerComponent::ReportProblem(std::string_view message)
{
	if (hasReportedProblem) { return; }

	hasReportedProblem = true;
	Log::Write(LogLevel::Warning, "SequencePlayerComponent", message);
}

TransformComponent* SequencePlayerComponent::GetSlotTarget(std::size_t slot) const
{
	if (slot < bindingOverrides.size() && bindingOverrides[slot].has_value()) { return bindingOverrides[slot]->Get(); }
	if (sequence->data.bindings[slot].spawn.empty()) { return bindings[slot].Get(); }
	return slot < spawnedObjects.size() ? spawnedObjects[slot].Get() : nullptr;
}

void SequencePlayerComponent::SpawnObjects()
{
	const SequenceData& data = sequence->data;
	World& world = GetGameObject()->GetWorld();
	spawnedObjects.resize(data.bindings.size());
	for (std::size_t slot = 0; slot < data.bindings.size(); ++slot)
	{
		const SequenceBinding& binding = data.bindings[slot];
		const bool overridden = slot < bindingOverrides.size() && bindingOverrides[slot].has_value();
		if (binding.spawn.empty() || overridden || spawnedObjects[slot].Get() != nullptr) { continue; }

		// 실패 이유는 LoadPrefab과 InstantiatePrefab이 로그로 남긴다.
		const std::shared_ptr<const Prefab> prefab = AssetManager::Get().LoadPrefab(binding.spawn);
		GameObject* root = prefab != nullptr ? InstantiatePrefab(world, *prefab, { .name = binding.slot }) : nullptr;
		if (root == nullptr)
		{
			Log::Write(LogLevel::Warning, "SequencePlayerComponent", std::format("슬롯 '{}'의 생성 경로 '{}'로 객체를 만들지 못해 건너뛴다.", binding.slot, binding.spawn));
			continue;
		}
		spawnedObjects[slot] = &root->GetTransformComponent();
		// 새 객체 기준으로 Play가 다시 채운다.
		relativeBases[slot].reset();
	}
}

void SequencePlayerComponent::RestoreHidden()
{
	for (const HiddenBase& base : hiddenBases)
	{
		if (TransformComponent* target = base.target.Get()) { target->GetGameObject()->SetHiddenInGame(base.hidden); }
	}
	hiddenBases.clear();
}

void SequencePlayerComponent::DestroySpawnedObjects()
{
	for (WeakObjectPtr<TransformComponent>& spawned : spawnedObjects)
	{
		if (TransformComponent* target = spawned.Get())
		{
			GameObject* object = target->GetGameObject();
			object->GetWorld().DestroyGameObject(object);
		}
		spawned = nullptr;
	}
}
