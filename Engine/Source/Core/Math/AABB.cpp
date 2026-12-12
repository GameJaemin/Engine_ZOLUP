#include "AABB.h"

#include "Matrix4x4.h"

#include <cmath>

AABB AABB::Transformed(const Matrix4x4& matrix) const
{
	const Vector3 center = matrix.TransformPoint(GetCenter());
	const Vector3 extents = GetExtents();

	// 결과의 한 축 반 폭은 원래 세 축의 반 폭이 행렬을 거쳐 그 축 방향으로 늘어나는 길이의 합이다.
	const Vector3 newExtents{
		std::abs(matrix.m[0][0]) * extents.x + std::abs(matrix.m[1][0]) * extents.y + std::abs(matrix.m[2][0]) * extents.z,
		std::abs(matrix.m[0][1]) * extents.x + std::abs(matrix.m[1][1]) * extents.y + std::abs(matrix.m[2][1]) * extents.z,
		std::abs(matrix.m[0][2]) * extents.x + std::abs(matrix.m[1][2]) * extents.y + std::abs(matrix.m[2][2]) * extents.z
	};

	return AABB{ center - newExtents, center + newExtents };
}
