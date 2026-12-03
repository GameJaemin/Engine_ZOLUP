#pragma once

#include "Core/Math/Vector3.h"

class GameObject;

/** 막는 접촉 하나의 정보다. 닿아 있는 동안 매 물리 갱신 전달된다. 전달받은 함수 안에서만 쓰고 보관하지 않는다. */
struct HitInfo
{
	// 부딪힌 상대 콜라이더의 소유 객체다.
	GameObject& otherGameObject;
	// 접촉점들의 평균 위치다. 월드 좌표, cm 단위다.
	Vector3 contactPointCm;
	// 상대에서 알림을 받는 쪽을 향하는 월드 방향이다. 길이는 1이다.
	Vector3 normal;
	// 두 콜라이더가 법선 방향으로 서로 다가오는 속도다. cm/s 단위이고, 멀어지는 중이면 음수다.
	float approachSpeedCmPerSecond = 0.0f;
};
