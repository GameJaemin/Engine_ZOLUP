#pragma once

#include "Component/CapsuleColliderComponent.h"

/** 코드가 Move로 옮기고 벽과 바닥에 막히며 턱을 오르는 캡슐 콜라이더다. 정적 바디 대신 Kinematic 바디를 쓴다. */
class KinematicCapsuleComponent final : public CapsuleColliderComponent
{
public:
	/**
	 * velocity(cm/s)로 deltaTime(초)만큼 옮기고 객체 위치에 반영한다. 중력은 호출자가 속도에 넣는다.
	 * 루트 객체가 아니거나 바디가 없거나 입력이 유효하지 않으면 false이고 옮기지 않는다.
	 */
	bool Move(const Vector3& velocityCmPerSecond, float deltaTime);

	/** 마지막으로 성공한 Move에서 걸을 수 있는 경사의 바닥에 서 있었으면 true다. */
	bool IsOnGround() const { return onGround; }

	/** 걸어 오를 수 있는 최대 경사를 도 단위로 설정한다. 0 이상 90 이하만 받는다. */
	bool SetMaxSlopeAngle(float degrees);

	/** 걸어 오를 수 있는 턱 높이를 cm 단위로 설정한다. 유한한 0 이상만 받으며 0이면 턱을 오르지 않는다. */
	bool SetMaxStepHeight(float heightCm);

	/** 내리막이나 턱에서 바닥으로 끌어내리는 최대 거리를 cm 단위로 설정한다. 유한한 0 이상만 받으며 0이면 끌어내리지 않는다. */
	bool SetStickToFloorDistance(float distanceCm);

	float GetMaxSlopeAngle() const { return maxSlopeAngle; }
	float GetMaxStepHeight() const { return maxStepHeight; }
	float GetStickToFloorDistance() const { return stickToFloorDistance; }

protected:
	bool UsesKinematicBody() const override { return true; }

private:
	// 기본값은 Jolt 5.5.0 CharacterVirtual 기본값이다.
	float maxSlopeAngle = 50.0f;
	float maxStepHeight = 40.0f;
	float stickToFloorDistance = 50.0f;
	bool onGround = false;
};
