#pragma once

/** 3D 재생의 거리 감쇠 설정이다. 재생을 시작할 때 한 번 읽는다. 필드는 {.maxDistanceCm = 2000.0f}처럼 이름으로 지정한다. */
struct SoundAttenuation
{
	// 이 거리(cm)까지는 감쇠하지 않는다. 유한한 양수여야 한다.
	float minDistanceCm = 100.0f;
	// 0이면 거리에 반비례해 줄어들며 무음이 되지 않는다. 양수이면 minDistanceCm부터 이 거리(cm)까지 선형으로 줄어 무음이 되며, minDistanceCm보다 커야 한다.
	float maxDistanceCm = 0.0f;
};
