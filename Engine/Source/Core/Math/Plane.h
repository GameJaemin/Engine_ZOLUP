#pragma once

#include "Core/Math/Vector3.h"

/**
 * normal.Dot(p) + distance = 0인 평면이다. 식의 값이 양수인 쪽이 normal이 향하는 쪽이다.
 * normal이 단위 벡터면 GetSignedDistance는 평면까지의 실제 거리다.
 */
struct Plane
{
	/** point를 평면 식에 넣은 값을 반환한다. 양수면 normal이 향하는 쪽, 0이면 평면 위다. */
	float GetSignedDistance(const Vector3& point) const
	{
		return normal.Dot(point) + distance;
	}

	Vector3 normal;
	float distance = 0.0f;
};
