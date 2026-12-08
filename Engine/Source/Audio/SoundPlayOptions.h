#pragma once

#include "SoundGroupID.h"

/** 재생을 시작할 때 한 번 읽는 설정이다. 재생 중 볼륨 변경은 AudioSystem의 SetSoundVolume 또는 FadeSoundVolume을 쓴다. 필드는 {.volume = 0.5f}처럼 이름으로 지정한다. */
struct SoundPlayOptions
{
	// 시작 볼륨 배율이다. 1이 원래 크기이고 1보다 크면 증폭한다. 유한한 0 이상이어야 한다.
	float volume = 1.0f;
	// true이면 StopSound를 부를 때까지 처음부터 반복 재생한다. 저절로 끝나지 않는다.
	bool isLooping = false;
	// 재생 속도 배율이다. 1이 원래 속도이고 2면 두 배 빠르며 한 옥타브 높다. 유한한 0 초과여야 한다.
	float pitch = 1.0f;
	// 이 재생이 속할 묶음이다. 기본값은 묶음 없음이며, 묶음 없는 재생은 묶음 멈춤의 영향을 받지 않는다.
	SoundGroupID group;
};
