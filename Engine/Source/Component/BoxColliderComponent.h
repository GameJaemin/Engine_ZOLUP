#pragma once

#include "Component/ColliderComponent.h"
#include "Core/Math/Vector3.h"

/** 객체 원점 기준 로컬 박스 모양의 콜라이더다. */
class BoxColliderComponent final : public ColliderComponent
{
public:
	/** 로컬 중심을 cm 단위로 설정한다. 비유한 값은 거절하고 기존 박스를 유지한다. */
	[[nodiscard]] bool SetLocalCenter(const Vector3& newCenter);

	/** 로컬 반크기를 cm 단위로 설정한다. 각 축이 유한한 양수일 때만 저장한다. */
	[[nodiscard]] bool SetLocalHalfExtents(const Vector3& newHalfExtents);

	/** 두 입력이 모두 유효할 때만 로컬 중심과 반크기를 함께 저장한다. */
	[[nodiscard]] bool SetLocalBox(const Vector3& newCenter, const Vector3& newHalfExtents);

	/**
	 * 같은 객체 StaticMeshComponent의 메시 로컬 경계 상자에 중심과 반크기를 맞춘다.
	 * 메시가 없으면 false이고 기존 박스를 유지한다. 두께가 0인 축은 0.1cm로 한다.
	 */
	bool FitToStaticMesh();

	/** 객체 원점에서 로컬 박스 중심까지의 오프셋을 cm 단위로 반환한다. */
	Vector3 GetLocalCenter() const { return localCenter; }

	/** 로컬 박스 중심에서 각 축의 면까지의 거리를 cm 단위로 반환한다. */
	Vector3 GetLocalHalfExtents() const { return localHalfExtents; }

protected:
	/** 로컬 박스에 배율을 적용한다. 중심 오프셋은 배율 부호를 따르고 반크기는 배율 절댓값을 곱한다. */
	PhysicsShapeSettings MakeScaledShape(const Vector3& scale) const override;

private:
	Vector3 localCenter{};
	Vector3 localHalfExtents{ 50.0f, 50.0f, 50.0f };
};
