#pragma once

/** 키와 키 사이 값을 채우는 방식이다. */
enum class KeyInterpolation
{
	// 다음 키의 입력 값에 닿기 전까지 앞 키의 값을 그대로 유지한다.
	Step,
	// 앞뒤 키를 입력 값 비율로 섞는다.
	Linear
};
