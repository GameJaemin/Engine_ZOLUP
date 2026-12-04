#pragma once

#include "Component/ColliderComponent.h"

/** 객체 원점이 중심이고 Y축으로 선 캡슐 모양의 콜라이더다. */
class CapsuleColliderComponent final : public ColliderComponent
{
public:
	/** 반지름을 cm 단위로 설정한다. 유한한 양수만 받는다. halfHeight가 radius 이하이면 반지름 radius인 구가 된다. */
	bool SetRadius(float newRadius);

	/** 중심에서 캡슐 끝까지(반구 포함)의 거리를 cm 단위로 설정한다. 유한한 양수만 받는다. */
	bool SetHalfHeight(float newHalfHeight);

	/** 반지름을 cm 단위로 반환한다. */
	float GetRadius() const { return radius; }

	/** 중심에서 캡슐 끝까지(반구 포함)의 거리를 cm 단위로 반환한다. */
	float GetHalfHeight() const { return halfHeight; }

protected:
	/** 반지름은 X와 Z 배율 중 작은 절댓값을, 높이는 Y 배율 절댓값을 곱한다. */
	PhysicsShapeSettings MakeScaledShape(const Vector3& scale) const override;

private:
	// 기본값은 사람 크기다(전체 키 176cm). 두 값은 서로 고치지 않으며 구 처리는 Jolt 모양을 만들 때 한다.
	float radius = 34.0f;
	float halfHeight = 88.0f;
};
