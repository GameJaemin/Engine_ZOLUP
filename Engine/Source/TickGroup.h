#pragma once

#include <cstddef>

/** World가 한 프레임 안에서 Tick을 부르는 단계다. 물리 갱신을 기준으로 앞과 뒤로 나눈다. */
enum class TickGroup : unsigned char
{
	// 물리 갱신 전에 돈다. 이동처럼 물리가 이어서 해결할 변화를 만든다.
	PrePhysics,
	// 물리 갱신 후에 돈다. 카메라 따라가기처럼 최종 위치를 읽는다.
	PostPhysics,
};

// TickGroup 값의 개수다. 값을 추가하면 함께 바꾼다.
inline constexpr std::size_t TickGroupCount = 2;
