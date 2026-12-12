#pragma once

#include "Core/Math/Vector3.h"

struct Matrix4x4;

/** 좌표축에 나란한 상자다. 좌표계와 단위는 사용하는 쪽이 정한다. */
struct AABB
{
	/** 두 모서리의 가운데 점을 반환한다. */
	Vector3 GetCenter() const
	{
		return (minimum + maximum) * 0.5f;
	}

	/** 중심에서 각 축 방향 면까지의 거리, 즉 축별 크기의 절반을 반환한다. */
	Vector3 GetExtents() const
	{
		return (maximum - minimum) * 0.5f;
	}

	/**
	 * 아핀 행렬(넷째 열이 0, 0, 0, 1)로 옮긴 상자를 감싸는 좌표축 상자를 반환한다.
	 * 회전이 있으면 원래 상자보다 커질 수 있지만, 옮긴 꼭짓점 8개는 항상 결과 안에 든다.
	 */
	AABB Transformed(const Matrix4x4& matrix) const;

	// 각 축에서 가장 작은 좌표를 모은 모서리와 가장 큰 좌표를 모은 모서리다. 모든 축에서 minimum <= maximum이어야 한다.
	Vector3 minimum;
	Vector3 maximum;
};
