#pragma once

#include "Core/Math/KeyInterpolation.h"
#include "Core/Math/Transform.h"

#include <vector>

/** 시각에 따라 Transform 하나를 돌려주는 키 목록이다. 키 하나가 그 시각의 위치, 회전, 크기를 함께 가진다. */
struct TransformCurve
{
	// 위치, 회전, 크기에 함께 쓰는 보간 방식. Linear에서 회전은 구면 선형 보간(slerp)을 쓴다.
	KeyInterpolation interpolation = KeyInterpolation::Linear;
	// 키 시각(초). 뒤로 갈수록 엄격히 커진다.
	std::vector<float> times;
	// times와 같은 개수와 순서의 값. 좌표계는 쓰는 쪽이 정하며 회전은 단위 쿼터니언이다.
	std::vector<Transform> values;

	/** 키가 하나 이상이고, times와 values 개수가 같고, 시각이 엄격히 커지면 true다. */
	bool IsValid() const;

	/** time초의 값을 반환한다. 첫 키보다 앞(NaN 포함)이면 첫 키, 마지막 키보다 뒤면 마지막 키 값이다. IsValid일 때만 부른다. */
	Transform Sample(float time) const;
};
