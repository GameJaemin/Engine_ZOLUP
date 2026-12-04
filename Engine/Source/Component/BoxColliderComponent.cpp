#include "BoxColliderComponent.h"

#include <cmath>

namespace
{
	bool IsFinite(const Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}
}

PhysicsShapeSettings BoxColliderComponent::MakeScaledShape(const Vector3& scale) const
{
	return PhysicsShapeSettings{
		// 음수 배율은 중심 오프셋의 방향을 뒤집지만 반크기는 거리다.
		.centerCm = { localCenter.x * scale.x, localCenter.y * scale.y, localCenter.z * scale.z },
		.shape = PhysicsBoxShape{ {
			localHalfExtents.x * std::abs(scale.x),
			localHalfExtents.y * std::abs(scale.y),
			localHalfExtents.z * std::abs(scale.z)
		} }
	};
}

bool BoxColliderComponent::SetLocalCenter(const Vector3& newCenter)
{
	return SetLocalBox(newCenter, localHalfExtents);
}

bool BoxColliderComponent::SetLocalHalfExtents(const Vector3& newHalfExtents)
{
	return SetLocalBox(localCenter, newHalfExtents);
}

bool BoxColliderComponent::SetLocalBox(const Vector3& newCenter, const Vector3& newHalfExtents)
{
	if (!IsFinite(newCenter) || !IsFinite(newHalfExtents)) { return false; }
	if (newHalfExtents.x <= 0.0f || newHalfExtents.y <= 0.0f || newHalfExtents.z <= 0.0f) { return false; }

	localCenter = newCenter;
	localHalfExtents = newHalfExtents;
	return true;
}
