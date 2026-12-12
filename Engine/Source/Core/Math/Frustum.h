#pragma once

#include "Core/Math/Plane.h"

#include <array>

struct AABB;
struct Matrix4x4;

/** 카메라가 보는 공간을 둘러싼 평면 6개다. 각 normal은 바깥을 향하는 단위 벡터다. */
struct Frustum
{
	/**
	 * 행 벡터 규약의 view * projection에서 D3D 클립 공간(-w <= x, y <= w, 0 <= z <= w)의 평면을 만든다.
	 * 원근과 직교 투영에 모두 쓸 수 있다. 길이를 정할 수 없는 평면은 아무것도 걸러내지 않는 0 평면으로 둔다.
	 */
	static Frustum FromViewProjection(const Matrix4x4& viewProjection);

	/** bounds 전체가 어느 한 평면의 바깥에 있으면 true다. 평면에 걸치거나 값이 NaN이면 false다. */
	bool IsOutside(const AABB& bounds) const;

	// 왼쪽, 오른쪽, 아래, 위, near, far 순서다.
	std::array<Plane, 6> planes;
};
