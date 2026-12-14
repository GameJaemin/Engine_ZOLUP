#include "SplineAnimateComponent.h"

#include "Component/SplineComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Quaternion.h"
#include "GameObject.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
	// Unity SplineAnimate와 같은 2차식이다.
	float ApplyEasing(float t, SplineAnimateEasingMode easing)
	{
		switch (easing)
		{
		case SplineAnimateEasingMode::EaseIn: return t * t;
		case SplineAnimateEasingMode::EaseOut: return t * (2.0f - t);
		case SplineAnimateEasingMode::EaseInOut: return t <= 0.5f ? 2.0f * t * t : 4.0f * t - 2.0f * t * t - 1.0f;
		default: return t;
		}
	}

	Vector3 GetAxisVector(SplineAnimateAlignAxis axis)
	{
		switch (axis)
		{
		case SplineAnimateAlignAxis::XAxis: return { 1.0f, 0.0f, 0.0f };
		case SplineAnimateAlignAxis::YAxis: return { 0.0f, 1.0f, 0.0f };
		case SplineAnimateAlignAxis::NegativeXAxis: return { -1.0f, 0.0f, 0.0f };
		case SplineAnimateAlignAxis::NegativeYAxis: return { 0.0f, -1.0f, 0.0f };
		case SplineAnimateAlignAxis::NegativeZAxis: return { 0.0f, 0.0f, -1.0f };
		default: return { 0.0f, 0.0f, 1.0f };
		}
	}
}

SplineAnimateComponent::SplineAnimateComponent()
{
	primaryTick.canEverTick = true;
}

SplineComponent* SplineAnimateComponent::GetSpline() const
{
	return spline.Get();
}

void SplineAnimateComponent::SetSpline(SplineComponent* newSpline)
{
	spline = newSpline;
}

bool SplineAnimateComponent::SetDuration(float value)
{
	if (!std::isfinite(value) || value <= 0.0f) { return false; }
	duration = value;
	return true;
}

bool SplineAnimateComponent::SetMaxSpeed(float value)
{
	if (!std::isfinite(value) || value <= 0.0f) { return false; }
	maxSpeed = value;
	return true;
}

bool SplineAnimateComponent::SetStartOffset(float value)
{
	// NaN은 두 비교가 모두 거짓이라 여기서 걸러진다.
	if (!(value >= 0.0f && value <= 1.0f)) { return false; }
	startOffset = value;
	return true;
}

void SplineAnimateComponent::Restart(bool autoplay)
{
	elapsedTime = 0.0f;
	playing = autoplay;
	UpdateTransform();
}

void SplineAnimateComponent::BeginPlay()
{
	Component::BeginPlay();
	Restart(autoPlay);
}

void SplineAnimateComponent::Tick(float deltaTime)
{
	if (!playing) { return; }
	elapsedTime += deltaTime;
	UpdateTransform();
}

void SplineAnimateComponent::UpdateTransform()
{
	const SplineComponent* path = spline.Get();
	TransformComponent* transform = GetGameObject()->GetComponent<TransformComponent>();
	if (path == nullptr || transform == nullptr) { return; }

	const float length = path->GetLength();
	const SplineSample sample = path->GetSampleAtDistance(CalculateProgress(length) * length);
	// 부모 크기가 0이라 옮길 수 없으면 이번 프레임은 제자리에 둔다.
	transform->SetWorldPosition(sample.position);
	if (alignment == SplineAnimateAlignmentMode::None) { return; }

	// World는 기본값 그대로 월드 +Z와 +Y다.
	Vector3 forward{ 0.0f, 0.0f, 1.0f };
	Vector3 up{ 0.0f, 1.0f, 0.0f };
	if (alignment == SplineAnimateAlignmentMode::SplineElement)
	{
		forward = sample.tangent;
		up = sample.up;
	}
	else if (alignment == SplineAnimateAlignmentMode::SplineObject)
	{
		const TransformComponent* pathTransform = path->GetGameObject()->GetComponent<TransformComponent>();
		forward = pathTransform->GetForwardVector();
		up = pathTransform->GetUpVector();
	}

	// 두 객체 축이 같은 선이면 objectAxes가 없어 회전을 바꾸지 않는다.
	const std::optional<Quaternion> target = Quaternion::CreateFromLookRotation(forward, up);
	const std::optional<Quaternion> objectAxes = Quaternion::CreateFromLookRotation(GetAxisVector(objectForwardAxis), GetAxisVector(objectUpAxis));
	if (!target.has_value() || !objectAxes.has_value()) { return; }

	// Unity와 같이 LookRotation(forward, up) * Inverse(LookRotation(객체 전방 축, 객체 위 축))이다.
	// 행 벡터 규칙이라 먼저 적용할 역회전을 왼쪽에 둔다. 그래서 객체의 objectForwardAxis가 forward를, objectUpAxis가 up을 향한다.
	const Matrix4x4 rotation = Matrix4x4::CreateFromQuaternion(objectAxes->GetInverse()) * Matrix4x4::CreateFromQuaternion(*target);
	transform->SetWorldRotation(Quaternion::CreateFromRotationMatrix(rotation));
}

float SplineAnimateComponent::GetLinearLoopDuration(float length) const
{
	// Easing이 있으면 평균 속력이 최고 속력의 절반이라, 같은 duration이나 maxSpeed에서 직선 속력 바퀴는 절반 시간이다.
	if (animationMethod == SplineAnimateMethod::Time)
	{
		return easing == SplineAnimateEasingMode::None ? duration : duration * 0.5f;
	}
	return length / maxSpeed;
}

float SplineAnimateComponent::CalculateProgress(float length) const
{
	const float linearDuration = GetLinearLoopDuration(length);
	// Speed 방식에서 길이가 0이면 돌 거리가 없으므로 출발 위치에 둔다.
	if (linearDuration <= 0.0f) { return startOffset; }

	const float loopDuration = easing == SplineAnimateEasingMode::None ? linearDuration : linearDuration * 2.0f;
	float progress = 0.0f;
	switch (loop)
	{
	case SplineAnimateLoopMode::Once:
		progress = ApplyEasing(std::min(elapsedTime, loopDuration) / loopDuration, easing);
		break;
	case SplineAnimateLoopMode::Loop:
		progress = ApplyEasing(std::fmod(elapsedTime, loopDuration) / loopDuration, easing);
		break;
	case SplineAnimateLoopMode::PingPong:
	{
		// 두 바퀴 시간을 주기로 앞 절반은 가고 뒤 절반은 돌아온다.
		const float phase = std::fmod(elapsedTime, loopDuration * 2.0f);
		const float time = phase <= loopDuration ? phase : loopDuration * 2.0f - phase;
		progress = ApplyEasing(time / loopDuration, easing);
		break;
	}
	case SplineAnimateLoopMode::LoopEaseInOnce:
	{
		const bool easesIn = easing == SplineAnimateEasingMode::EaseIn || easing == SplineAnimateEasingMode::EaseInOut;
		if (easesIn && elapsedTime < loopDuration)
		{
			// 첫 바퀴는 EaseIn으로 출발해 끝에서 최고 속력에 닿고, 다음 바퀴부터 그 속력을 유지한다.
			progress = ApplyEasing(elapsedTime / loopDuration, SplineAnimateEasingMode::EaseIn);
		}
		else
		{
			const float currentDuration = easesIn ? linearDuration : loopDuration;
			progress = std::fmod(elapsedTime, currentDuration) / currentDuration;
		}
		break;
	}
	}

	// 1을 넘으면 처음부터 다시 세되, 정확히 1(Once의 끝)은 끝 위치로 둔다.
	float offsetProgress = progress + startOffset;
	if (offsetProgress > 1.0f) { offsetProgress -= 1.0f; }
	return offsetProgress;
}
