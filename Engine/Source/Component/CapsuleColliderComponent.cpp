#include "CapsuleColliderComponent.h"

#include <algorithm>
#include <cmath>

PhysicsShapeSettings CapsuleColliderComponent::MakeScaledShape(const Vector3& scale) const
{
	return PhysicsShapeSettings{
		.centerCm = {},
		.shape = PhysicsCapsuleShape{
			// 둘레는 원이라 X와 Z 배율이 다르면 작은 쪽을 쓴다.
			.radiusCm = radius * (std::min)(std::abs(scale.x), std::abs(scale.z)),
			.halfHeightCm = halfHeight * std::abs(scale.y)
		}
	};
}

bool CapsuleColliderComponent::SetRadius(float newRadius)
{
	if (!std::isfinite(newRadius) || newRadius <= 0.0f) { return false; }

	radius = newRadius;
	return true;
}

bool CapsuleColliderComponent::SetHalfHeight(float newHalfHeight)
{
	if (!std::isfinite(newHalfHeight) || newHalfHeight <= 0.0f) { return false; }

	halfHeight = newHalfHeight;
	return true;
}
