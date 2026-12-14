#pragma once

#include "Component.h"
#include "WeakObjectPtr.h"

class SplineComponent;

/** 경로 한 바퀴의 시간을 정하는 방식이다. Unity SplineAnimate.Method와 같다. */
enum class SplineAnimateMethod
{
	// duration초에 한 바퀴를 돈다.
	Time,
	// maxSpeed(cm/s)로 돈다. 한 바퀴 시간은 경로 길이로 정해진다.
	Speed
};

/** 한 바퀴 안에서 빠르기를 바꾸는 방식이다. 모두 2차식이다. */
enum class SplineAnimateEasingMode
{
	None,
	EaseIn,
	EaseOut,
	EaseInOut
};

/** 끝에 닿았을 때의 동작이다. */
enum class SplineAnimateLoopMode
{
	// 끝에서 멈춘다.
	Once,
	// 처음으로 돌아가 계속 돈다.
	Loop,
	// 계속 돌며, EaseIn이나 EaseInOut이면 첫 바퀴만 천천히 출발한다.
	LoopEaseInOnce,
	// 끝에서 방향을 바꿔 왕복한다.
	PingPong
};

/** 객체 회전을 맞출 기준이다. Unity SplineAnimate.AlignmentMode와 같다. */
enum class SplineAnimateAlignmentMode
{
	// 회전을 바꾸지 않는다.
	None,
	// 경로의 진행 방향과 위쪽에 맞춘다.
	SplineElement,
	// 경로 객체의 전방과 위쪽에 맞춘다.
	SplineObject,
	// 월드 +Z와 +Y에 맞춘다.
	World
};

/** 객체의 로컬 축이다. Unity SplineComponent.AlignAxis와 같은 순서다. */
enum class SplineAnimateAlignAxis
{
	XAxis,
	YAxis,
	ZAxis,
	NegativeXAxis,
	NegativeYAxis,
	NegativeZAxis
};

/**
 * 플레이 중 SplineComponent 경로를 따라 이 객체의 월드 위치와 회전을 옮긴다. 설정 값과 계산은 Unity SplineAnimate를 따른다.
 * 길이 단위는 cm, 시간 단위는 초다. 빛이나 파티클 컴포넌트와 같은 객체에 붙인다.
 */
class SplineAnimateComponent : public Component
{
	// 생성
public:
	SplineAnimateComponent();

	// 설정
public:
	/** 따라갈 경로다. 비소유이며 경로 객체가 삭제되면 nullptr다. */
	SplineComponent* GetSpline() const;
	void SetSpline(SplineComponent* newSpline);

	SplineAnimateMethod GetAnimationMethod() const { return animationMethod; }
	void SetAnimationMethod(SplineAnimateMethod value) { animationMethod = value; }

	/** Time 방식의 한 바퀴 시간(초)이다. 유한한 양수만 받고, 아니면 바꾸지 않고 false를 반환한다. */
	float GetDuration() const { return duration; }
	bool SetDuration(float value);

	/** Speed 방식의 최고 속력(cm/s)이다. Easing이 있으면 가장 빠른 순간의 속력이다. 유한한 양수만 받는다. */
	float GetMaxSpeed() const { return maxSpeed; }
	bool SetMaxSpeed(float value);

	SplineAnimateEasingMode GetEasing() const { return easing; }
	void SetEasing(SplineAnimateEasingMode value) { easing = value; }

	SplineAnimateLoopMode GetLoop() const { return loop; }
	void SetLoop(SplineAnimateLoopMode value) { loop = value; }

	/** 출발 위치를 경로 길이에 대한 비율(0~1)로 앞당긴다. 0 이상 1 이하만 받는다. */
	float GetStartOffset() const { return startOffset; }
	bool SetStartOffset(float value);

	/** 켜면 BeginPlay에서 처음 위치에 놓고 재생을 시작한다. 끄면 처음 위치에만 놓는다. */
	bool IsAutoPlay() const { return autoPlay; }
	void SetAutoPlay(bool value) { autoPlay = value; }

	SplineAnimateAlignmentMode GetAlignment() const { return alignment; }
	void SetAlignment(SplineAnimateAlignmentMode value) { alignment = value; }

	/**
	 * 맞춘 방향과 위쪽을 향할 객체의 로컬 축이다. 두 축이 같은 축이나 반대 축이면 회전을 바꾸지 않는다.
	 * 저장 값을 하나씩 불러오는 중간에는 잠시 같을 수 있어 setter는 거부하지 않는다.
	 */
	SplineAnimateAlignAxis GetObjectForwardAxis() const { return objectForwardAxis; }
	void SetObjectForwardAxis(SplineAnimateAlignAxis value) { objectForwardAxis = value; }
	SplineAnimateAlignAxis GetObjectUpAxis() const { return objectUpAxis; }
	void SetObjectUpAxis(SplineAnimateAlignAxis value) { objectUpAxis = value; }

private:
	WeakObjectPtr<SplineComponent> spline;
	SplineAnimateMethod animationMethod = SplineAnimateMethod::Time;
	float duration = 1.0f;
	// Unity 기본값 10 m/s를 cm로 바꾼 값이다.
	float maxSpeed = 1000.0f;
	SplineAnimateEasingMode easing = SplineAnimateEasingMode::None;
	SplineAnimateLoopMode loop = SplineAnimateLoopMode::Loop;
	float startOffset = 0.0f;
	bool autoPlay = true;
	SplineAnimateAlignmentMode alignment = SplineAnimateAlignmentMode::SplineElement;
	SplineAnimateAlignAxis objectForwardAxis = SplineAnimateAlignAxis::ZAxis;
	SplineAnimateAlignAxis objectUpAxis = SplineAnimateAlignAxis::YAxis;

	// 재생
public:
	void Play() { playing = true; }
	void Pause() { playing = false; }
	/** 지난 시간을 0으로 돌리고 처음 위치에 놓는다. autoplay가 true면 이어서 재생한다. */
	void Restart(bool autoplay);
	bool IsPlaying() const { return playing; }

	/** Restart(autoPlay)를 부른다. */
	void BeginPlay() override;
	/** 재생 중이면 지난 시간을 늘리고 위치를 옮긴다. */
	void Tick(float deltaTime) override;

private:
	/** 지난 시간에 맞는 경로 위 위치로 옮기고, alignment가 None이 아니면 회전도 맞춘다. 경로가 없으면 아무것도 하지 않는다. */
	void UpdateTransform();
	/** Easing이 없을 때의 한 바퀴 시간(초)이다. */
	float GetLinearLoopDuration(float length) const;
	/** 지난 시간을 Loop, Easing, StartOffset을 적용한 경로 비율(0~1)로 바꾼다. */
	float CalculateProgress(float length) const;

	// 재생을 시작하거나 Restart한 뒤 흐른 시간(초). 저장하지 않는다.
	float elapsedTime = 0.0f;
	bool playing = false;
};
