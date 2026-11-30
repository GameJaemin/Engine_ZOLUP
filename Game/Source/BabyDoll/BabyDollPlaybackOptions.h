#pragma once

#include <cmath>

/** 재생 시작 전에 적용한다. volume은 선형 배율 [0, 1], pitch는 속도/음높이 배율 [0.25, 4]다. */
struct BabyDollPlaybackOptions
{
	float volume = 1.0f;
	float pitch = 1.0f;
	/** 3D 재생에서 양수이면 이 거리(cm)까지 선형 감쇠해 무음이 된다. 0은 기존 역거리 감쇠다. */
	float maxDistanceCm = 0.0f;
	bool looping = false;

	bool IsValid() const
	{
		return std::isfinite(volume) && volume >= 0.0f && volume <= 1.0f && std::isfinite(pitch) && pitch >= 0.25f && pitch <= 4.0f && std::isfinite(maxDistanceCm) && maxDistanceCm >= 0.0f;
	}
};
