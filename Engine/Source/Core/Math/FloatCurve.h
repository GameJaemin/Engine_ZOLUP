#pragma once

#include "Core/Math/KeyInterpolation.h"
#include "Core/Math/Vector2.h"

#include <vector>

/** 입력 값에 따라 실수 하나를 돌려주는 키 목록이다. 입력의 뜻(시각, 거리 등)은 쓰는 쪽이 정한다. */
struct FloatCurve
{
	// x = 입력 값, y = 그 입력에서의 값
	std::vector<Vector2> keys;
	KeyInterpolation interpolation = KeyInterpolation::Step;

	/** 키가 하나 이상이고 x가 뒤로 갈수록 엄격히 커지면 true다. */
	bool IsValid() const;

	/** 마지막 키의 x다. IsValid일 때만 부른다. */
	float GetLastKeyInput() const;

	/** input에서의 값을 반환한다. 첫 키 앞은 첫 키 값, 마지막 키 뒤는 마지막 키 값이다. IsValid일 때만 부른다. */
	float Sample(float input) const;
};
