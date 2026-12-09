#include "SelectionBounds.h"

#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"

#include <algorithm>
#include <memory>

namespace
{
	/** point가 들어가도록 bounds를 넓힌다. 비어 있으면 point 하나만 담은 상자로 시작한다. */
	void ExpandToInclude(std::optional<AABB>& bounds, const Vector3& point)
	{
		if (!bounds.has_value())
		{
			bounds = AABB{ point, point };
			return;
		}

		bounds->minimum.x = (std::min)(bounds->minimum.x, point.x);
		bounds->minimum.y = (std::min)(bounds->minimum.y, point.y);
		bounds->minimum.z = (std::min)(bounds->minimum.z, point.z);
		bounds->maximum.x = (std::max)(bounds->maximum.x, point.x);
		bounds->maximum.y = (std::max)(bounds->maximum.y, point.y);
		bounds->maximum.z = (std::max)(bounds->maximum.z, point.z);
	}

	/** gameObject와 자손의 메시 정점을 월드 좌표로 옮겨 bounds에 합친다. */
	void AppendMeshBounds(const GameObject& gameObject, std::optional<AABB>& bounds)
	{
		const TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			const StaticMeshComponent* meshComponent = dynamic_cast<const StaticMeshComponent*>(component.get());
			if (transform == nullptr || meshComponent == nullptr || !IsAssetUsable(meshComponent->GetStaticMesh())) { continue; }

			const Matrix4x4 worldMatrix = transform->GetWorldMatrix();
			for (const MeshVertex& vertex : meshComponent->GetStaticMesh()->vertices)
			{
				ExpandToInclude(bounds, worldMatrix.TransformPoint(vertex.position));
			}
		}

		for (const GameObject* child : gameObject.GetChildren())
		{
			AppendMeshBounds(*child, bounds);
		}
	}
}

std::optional<AABB> CalculateSelectionBounds(const GameObject& gameObject)
{
	std::optional<AABB> bounds;
	AppendMeshBounds(gameObject, bounds);
	return bounds;
}
