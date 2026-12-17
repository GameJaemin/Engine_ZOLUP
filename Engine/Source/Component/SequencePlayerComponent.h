#pragma once

#include "Component.h"
#include "ComponentFloatField.h"
#include "Core/Math/Transform.h"
#include "WeakObjectPtr.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

class AnimationComponent;
class GameObject;
class Sequence;
class TransformComponent;

/**
 * 시퀀스 하나를 재생해 슬롯에 연결한 객체의 Transform, 컴포넌트 실수 필드, 켜고 끄기, 보이기를 시각에 맞춰 바꾼다.
 * 애니메이션 구간은 그 슬롯의 AnimationComponent에 구간 시각의 클립 자세를 넣는다(FindAnimationTarget).
 * 카메라 컷 구간에는 그 슬롯 객체의 CameraComponent를 World 카메라 요청으로 넣는다.
 * 기본 재생이 끝나거나 Stop하면 카메라 요청을 빼고 보이기(숨김)를 Play 직전 값으로 되돌린다.
 */
class SequencePlayerComponent : public Component
{
	// 생성
public:
	SequencePlayerComponent();

	// 시퀀스
public:
	/** 다른 시퀀스면 슬롯 표를 새 슬롯 수만큼 비우고(전부 nullptr) 재생을 멈춘다. 같으면 아무것도 바꾸지 않는다. */
	void SetSequence(std::shared_ptr<const Sequence> newSequence);
	const std::shared_ptr<const Sequence>& GetSequence() const { return sequence; }

private:
	std::shared_ptr<const Sequence> sequence;

	// 슬롯 표
public:
	/**
	 * 시퀀스 bindings 순서의 객체 목록을 받는다. 길이가 슬롯 수와 다르면 바꾸지 않고 false를 반환한다.
	 * 시퀀스가 Missing이면 슬롯 수를 알 수 없어 길이를 검사하지 않고 그대로 보관한다.
	 * Transform 키는 부모 기준 값이다. 이 컴포넌트의 객체나 그 조상을 연결해 끄면 재생도 멈춘다.
	 */
	bool SetBindings(std::vector<TransformComponent*> newBindings);
	/** 슬롯 순서의 객체 목록을 복사해 준다. 비어 있거나 객체가 삭제된 슬롯은 nullptr다. */
	std::vector<TransformComponent*> GetBindings() const;

	/** 슬롯 객체 자신, 없으면 자손을 깊이 우선으로 찾아 첫 AnimationComponent를 준다. 애니메이션 구간은 이 컴포넌트에 적용한다. */
	static AnimationComponent* FindAnimationTarget(GameObject& object);

private:
	// 시퀀스가 쓸 수 있는 상태면 길이가 슬롯 수와 같다. 비소유다.
	std::vector<WeakObjectPtr<TransformComponent>> bindings;

	// 실행 중 연결 덮어쓰기
public:
	/**
	 * 이름이 slot인 슬롯을 다음 Play부터 object로 바꿔 연결한다. 생성 슬롯이어도 객체를 만들지 않고 object를 움직인다(Unreal SetBinding).
	 * 저장하지 않으며 ResetBindingOverrides 또는 다른 시퀀스로 바꿀 때까지 남는다.
	 * 재생 또는 마지막 프레임 유지 중이거나 슬롯이나 객체가 없으면 false다.
	 */
	bool SetBindingOverride(std::string_view slot, TransformComponent* object);
	/** 덮어쓴 연결을 모두 지운다. 재생 또는 마지막 프레임 유지 중이면 false다. */
	bool ResetBindingOverrides();

private:
	// 슬롯마다 실행 중 덮어쓴 대상이다. 값이 있으면 그 슬롯은 생성과 SetBindings 연결 대신 이 객체를 쓴다(객체가 지워졌으면 빈 슬롯). 비소유다.
	std::vector<std::optional<WeakObjectPtr<TransformComponent>>> bindingOverrides;

	// 재생
public:
	/** 켜면 BeginPlay에서 Play를 부른다. */
	bool IsAutoPlay() const { return autoPlay; }
	void SetAutoPlay(bool value) { autoPlay = value; }

	/**
	 * 0초부터 재생하고 0초 값을 바로 적용한다. 시퀀스가 없거나 Missing이면 경고를 남기고 false를 반환한다.
	 * 생성 슬롯은 객체를 만들어 쓰며, 앞 재생에서 만든 객체가 살아 있으면 그대로 쓴다.
	 * 비어 있는 슬롯, 만들지 못한 생성 슬롯과 등록부에서 찾지 못한 실수 트랙은 경고를 남기고 건너뛴다.
	 * holdLastFrame이 true면 끝에서 재생 시각을 멈추고 카메라 요청, 숨김, 생성 슬롯을 Stop까지 유지한다.
	 */
	bool Play(bool holdLastFrame = false);
	/** 재생을 멈추고 카메라 요청을 빼고, 숨김을 되돌리고, 생성 슬롯의 객체를 지운다. 연결한 객체의 다른 바뀐 값은 그대로 둔다. */
	void Stop();
	/** 끝 시각을 적용하고 Play에서 선택한 종료 방식을 따른다. 재생 전이면 기본 Play로 준비한다. 컷신 건너뛰기에 쓴다. */
	void GoToEnd();
	bool IsPlaying() const { return playing; }
	bool IsHoldingLastFrame() const { return holdLastFrame && !playing; }

	void BeginPlay() override;
	/** 재생 중이면 카메라 요청을 빼고, 숨김을 되돌리고, 생성 슬롯의 객체를 지운다. */
	void EndPlay() override;
	/** 재생 중이면 시각을 진행하고 값을 적용한다. 길이에 닿으면 마지막 값을 적용하고 멈춘다. */
	void Tick(float deltaTime) override;

private:
	void FinishPlayback();
	/** time초의 값을 연결된 객체마다 켜고 끄기, 보이기, Transform, 실수 필드, 애니메이션 구간 순서로 적용한 뒤 카메라 컷을 정한다. */
	void Evaluate(float time);
	/** 아직 남기지 않았으면 경고를 한 번 남긴다. Play가 되돌린다. */
	void ReportProblem(std::string_view message);
	/** time초에 해당하는 컷의 카메라를 요청한다. 컷이 바뀔 때만 World 요청을 바꾼다. */
	void ApplyCameraCut(float time);
	/** 넣어 둔 카메라 요청이 있으면 뺀다. */
	void ReleaseCameraCut();
	/** time초에 해당하는 구간이 있으면 그 클립 시각의 자세를 슬롯의 AnimationComponent에 넣는다. */
	void ApplyAnimationSection(std::size_t slot, float time);
	/** 덮어쓴 슬롯이면 덮어쓴 객체, 생성 슬롯이면 만든 객체, 아니면 연결한 객체를 준다. 없으면 nullptr다. 시퀀스를 쓸 수 있을 때만 부른다. */
	TransformComponent* GetSlotTarget(std::size_t slot) const;
	/** 덮어쓰지 않은 생성 슬롯 중 살아 있는 객체가 없는 칸에 객체를 만든다. 실패한 칸은 경고를 남기고 비워 둔다. 시퀀스를 쓸 수 있을 때만 부른다. */
	void SpawnObjects();
	/** 만든 객체를 모두 삭제 예정으로 표시하고 칸을 비운다. */
	void DestroySpawnedObjects();
	/** Play가 기억한 숨김 값으로 대상 객체를 되돌리고 목록을 비운다. 지워진 대상은 건너뛴다. */
	void RestoreHidden();

	// Play가 채운다. [슬롯][실수 트랙] 순서이며 찾지 못한 트랙은 type이 nullptr다.
	std::vector<std::vector<ComponentFloatField>> floatFields;
	// Play가 채운다. 슬롯마다 애니메이션 구간을 받을 컴포넌트다. 비소유다.
	std::vector<WeakObjectPtr<AnimationComponent>> animationTargets;
	// 슬롯마다 Play가 만든 객체다. 생성 슬롯이 아니거나 지웠으면 비어 있다. 수명은 이 컴포넌트가 정하지만 소유는 World다.
	std::vector<WeakObjectPtr<TransformComponent>> spawnedObjects;
	// 슬롯마다 Relative Transform의 기준값이다. 그 슬롯을 처음 Play할 때 대상 객체의 Transform으로 채우고, SetSequence와 SetBindings가 비운다.
	// 생성 슬롯은 객체를 새로 만들 때 비워 새 객체 기준으로 다시 채운다.
	// 다시 Play해도 새로 채우지 않아 끝난 자리에서 한 번 더 움직이지 않는다.
	std::vector<std::optional<Transform>> relativeBases;
	// 보이기 키가 있는 슬롯의 대상과 Play 직전 숨김 값이다. Play가 채우고 RestoreHidden이 되돌린 뒤 비운다. 대상은 비소유다.
	struct HiddenBase
	{
		WeakObjectPtr<TransformComponent> target;
		bool hidden = false;
	};
	std::vector<HiddenBase> hiddenBases;
	// Play가 채운다. cameraCuts 순서의 슬롯 번호다.
	std::vector<std::size_t> cameraCutSlots;
	// 지금 요청을 넣은 컷 번호다. 넣지 않았으면 NoCameraCut이다.
	static constexpr std::size_t NoCameraCut = static_cast<std::size_t>(-1);
	std::size_t activeCameraCut = NoCameraCut;
	bool autoPlay = true;
	bool playing = false;
	bool holdLastFrame = false;
	// 재생 시각(초). 0부터 시퀀스 길이까지다. 저장하지 않는다.
	float currentTime = 0.0f;
	bool hasReportedProblem = false;
};
