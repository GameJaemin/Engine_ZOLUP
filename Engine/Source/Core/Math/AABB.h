#pragma once

#include "Core/Math/Vector3.h"

/** 좌표축에 나란한 상자다. 좌표계와 단위는 사용하는 쪽이 정한다. */
struct AABB
{
	// 각 축에서 가장 작은 좌표를 모은 모서리와 가장 큰 좌표를 모은 모서리다. 모든 축에서 minimum <= maximum이어야 한다.
	Vector3 minimum;
	Vector3 maximum;
};
