#include "CameraCeiling.h"

#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace
{
	/** 두 좌표축 상자가 겹치거나 맞닿으면 true다. */
	bool BoxesOverlap(const Vector3& minimum, const Vector3& maximum, const Vector3& low, const Vector3& high)
	{
		return !(maximum.x < low.x || minimum.x > high.x || maximum.y < low.y || minimum.y > high.y || maximum.z < low.z || minimum.z > high.z);
	}
}

void CameraCeiling::Build(const std::string& key, const GameObject& root)
{
	Group& group = groups[key];
	group.triangles.clear();
	group.minimum = { FLT_MAX, FLT_MAX, FLT_MAX };
	group.maximum = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
	std::vector<const GameObject*> nodes{ &root };
	for (std::size_t index = 0; index < nodes.size(); ++index)
	{
		const GameObject* node = nodes[index];
		for (const GameObject* child : node->GetChildren()) { nodes.push_back(child); }
		const auto* meshComponent = node->GetComponent<StaticMeshComponent>();
		const auto* transform = node->GetComponent<TransformComponent>();
		if (!meshComponent || !transform || !meshComponent->GetStaticMesh()) { continue; }
		const StaticMesh& mesh = *meshComponent->GetStaticMesh();
		const Matrix4x4 world = transform->GetWorldMatrix();
		for (std::size_t corner = 0; corner + 2 < mesh.indices.size(); corner += 3)
		{
			const std::uint32_t ia = mesh.indices[corner], ib = mesh.indices[corner + 1], ic = mesh.indices[corner + 2];
			if (ia >= mesh.vertices.size() || ib >= mesh.vertices.size() || ic >= mesh.vertices.size()) { continue; }
			Triangle triangle{ world.TransformPoint(mesh.vertices[ia].position), world.TransformPoint(mesh.vertices[ib].position),
				world.TransformPoint(mesh.vertices[ic].position) };
			triangle.minimum = { (std::min)({ triangle.a.x, triangle.b.x, triangle.c.x }), (std::min)({ triangle.a.y, triangle.b.y, triangle.c.y }),
				(std::min)({ triangle.a.z, triangle.b.z, triangle.c.z }) };
			triangle.maximum = { (std::max)({ triangle.a.x, triangle.b.x, triangle.c.x }), (std::max)({ triangle.a.y, triangle.b.y, triangle.c.y }),
				(std::max)({ triangle.a.z, triangle.b.z, triangle.c.z }) };
			group.triangles.push_back(triangle);
			group.minimum = { (std::min)(group.minimum.x, triangle.minimum.x), (std::min)(group.minimum.y, triangle.minimum.y),
				(std::min)(group.minimum.z, triangle.minimum.z) };
			group.maximum = { (std::max)(group.maximum.x, triangle.maximum.x), (std::max)(group.maximum.y, triangle.maximum.y),
				(std::max)(group.maximum.z, triangle.maximum.z) };
		}
	}
}

void CameraCeiling::SetEnabled(const std::string& key, bool enabled)
{
	if (auto found = groups.find(key); found != groups.end()) { found->second.enabled = enabled; }
}

float CameraCeiling::Clip(const Vector3& origin, const Vector3& direction, float distance, float radius) const
{
	if (distance <= 0.0f) { return distance; }
	const Vector3 end = origin + direction * distance;
	const Vector3 low{ (std::min)(origin.x, end.x) - radius, (std::min)(origin.y, end.y) - radius, (std::min)(origin.z, end.z) - radius };
	const Vector3 high{ (std::max)(origin.x, end.x) + radius, (std::max)(origin.y, end.y) + radius, (std::max)(origin.z, end.z) + radius };
	float available = distance;
	for (const auto& [key, group] : groups)
	{
		if (!group.enabled) { continue; }
		// 묶음 상자가 구간과 겹치지 않으면 그 안의 삼각형도 모두 겹치지 않으므로 삼각형을 보지 않는다.
		if (!BoxesOverlap(group.minimum, group.maximum, low, high)) { continue; }
		for (const Triangle& triangle : group.triangles)
		{
			if (!BoxesOverlap(triangle.minimum, triangle.maximum, low, high)) { continue; }
			const Vector3 edge1 = triangle.b - triangle.a, edge2 = triangle.c - triangle.a;
			Vector3 normal = edge1.Cross(edge2);
			const float area = normal.Length();
			if (area < 0.0001f) { continue; }
			normal = normal / area;
			// 구 중심이 면에서 radius만큼 떨어지도록 면을 카메라 쪽으로 밀어낸 평면과 교차시킨다.
			const float facing = normal.Dot(direction);
			if (std::abs(facing) < 0.0001f) { continue; }
			const Vector3 offset = normal * (facing > 0.0f ? -radius : radius);
			const Vector3 a = triangle.a + offset;
			const float hit = normal.Dot(a - origin) / facing;
			if (hit < 0.0f || hit >= available) { continue; }
			// 교차점이 삼각형(반경만큼 여유) 안인지 무게중심 좌표로 확인한다.
			const Vector3 point = origin + direction * hit - offset;
			const Vector3 toPoint = point - triangle.a;
			const float d00 = edge1.Dot(edge1), d01 = edge1.Dot(edge2), d11 = edge2.Dot(edge2);
			const float d20 = toPoint.Dot(edge1), d21 = toPoint.Dot(edge2);
			const float denominator = d00 * d11 - d01 * d01;
			if (std::abs(denominator) < 0.0001f) { continue; }
			const float v = (d11 * d20 - d01 * d21) / denominator;
			const float w = (d00 * d21 - d01 * d20) / denominator;
			const float u = 1.0f - v - w;
			const float slack = radius / (std::max)(1.0f, std::sqrt((std::min)(d00, d11)));
			if (u < -slack || v < -slack || w < -slack) { continue; }
			available = (std::max)(0.0f, hit);
		}
	}
	return available;
}
