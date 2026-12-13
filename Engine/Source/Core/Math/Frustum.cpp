#include "Frustum.h"

#include "AABB.h"
#include "Matrix4x4.h"

#include <cmath>
#include <cstddef>

Frustum Frustum::FromViewProjection(const Matrix4x4& viewProjection)
{
	// 클립 좌표의 한 성분은 월드 위치(x, y, z, 1)와 행렬 한 열의 내적이다. 열의 앞 세 값이 normal, 마지막 값이 distance다.
	const auto column = [&viewProjection](std::size_t index)
	{
		return Plane{ Vector3{ viewProjection.m[0][index], viewProjection.m[1][index], viewProjection.m[2][index] }, viewProjection.m[3][index] };
	};
	const auto add = [](const Plane& left, const Plane& right) { return Plane{ left.normal + right.normal, left.distance + right.distance }; };
	const auto subtract = [](const Plane& left, const Plane& right) { return Plane{ left.normal - right.normal, left.distance - right.distance }; };

	// 안쪽 조건(값 >= 0)의 평면을 뒤집어 바깥을 향하게 하고 normal 길이를 1로 맞춘다.
	// 길이가 0에 가까우면 아무것도 걸러내지 않도록 모든 값이 0인 평면을 쓴다.
	const auto toOutwardUnit = [](const Plane& inward)
	{
		const float length = inward.normal.Length();
		if (!(length > 0.00001f)) { return Plane{}; }
		return Plane{ inward.normal * (-1.0f / length), -inward.distance / length };
	};

	const Plane clipX = column(0);
	const Plane clipY = column(1);
	const Plane clipZ = column(2);
	const Plane clipW = column(3);

	Frustum frustum;
	frustum.planes = {
		toOutwardUnit(add(clipW, clipX)),      // 왼쪽: w + x >= 0
		toOutwardUnit(subtract(clipW, clipX)), // 오른쪽: w - x >= 0
		toOutwardUnit(add(clipW, clipY)),      // 아래: w + y >= 0
		toOutwardUnit(subtract(clipW, clipY)), // 위: w - y >= 0
		toOutwardUnit(clipZ),                  // near: z >= 0
		toOutwardUnit(subtract(clipW, clipZ))  // far: w - z >= 0
	};
	return frustum;
}

bool Frustum::IsOutside(const AABB& bounds) const
{
	const Vector3 center = bounds.GetCenter();
	const Vector3 extents = bounds.GetExtents();

	for (const Plane& plane : planes)
	{
		// 상자가 normal 방향으로 퍼진 반 폭이다. 중심이 이보다 더 바깥에 있으면 모든 꼭짓점이 바깥이다.
		const float radius = std::abs(plane.normal.x) * extents.x + std::abs(plane.normal.y) * extents.y + std::abs(plane.normal.z) * extents.z;
		if (plane.GetSignedDistance(center) > radius) { return true; }
	}
	return false;
}
