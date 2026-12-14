#include "BoxColliderComponent.h"

#include "Component/StaticMeshComponent.h"
#include "Core/Math/AABB.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"

#include <algorithm>
#include <cmath>

namespace
{
	// 평면 메시처럼 두께가 0인 축에 쓰는 반크기(cm)다. Inspector 칸의 최소값과 같다.
	constexpr float MinimumFitHalfExtent = 0.1f;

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

bool BoxColliderComponent::FitToStaticMesh()
{
	const GameObject* object = GetGameObject();
	if (object == nullptr) { return false; }
	const StaticMeshComponent* meshComponent = object->GetComponent<StaticMeshComponent>();
	if (meshComponent == nullptr || meshComponent->GetStaticMesh() == nullptr) { return false; }

	// 메시와 콜라이더는 같은 객체의 Transform을 따르므로 메시 로컬 경계를 그대로 로컬 박스로 쓴다.
	const AABB bounds = meshComponent->GetStaticMesh()->CalculateLocalBounds();
	const Vector3 extents = bounds.GetExtents();
	const Vector3 halfExtents{
		(std::max)(extents.x, MinimumFitHalfExtent),
		(std::max)(extents.y, MinimumFitHalfExtent),
		(std::max)(extents.z, MinimumFitHalfExtent)
	};
	return SetLocalBox(bounds.GetCenter(), halfExtents);
}
