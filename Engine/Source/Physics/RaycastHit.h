#pragma once

#include "Core/Math/Vector3.h"

class GameObject;

/** Raycast와 SweepShape가 맞힌 가장 가까운 콜라이더의 정보다. 소유 객체가 삭제되기 전까지만 유효하므로 보관하지 않는다. */
struct RaycastHit
{
	// 맞은 콜라이더의 소유 객체다.
	GameObject& gameObject;
	// 맞은 콜라이더 표면의 닿은 위치다. 월드 좌표, cm 단위다. distanceCm이 0이면 표면 위의 점이 아닐 수 있다.
	Vector3 pointCm;
	// 맞은 면에서 바깥을 향하는 월드 방향이다. 길이는 1이다. distanceCm이 0이면 면의 방향이 아닐 수 있다.
	Vector3 normal;
	// 시작 위치에서 닿을 때까지 움직인 거리(cm)다. 처음부터 닿아 있거나 겹쳐 있으면 0이다.
	float distanceCm = 0.0f;
};
