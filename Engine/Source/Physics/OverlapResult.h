#pragma once

class GameObject;

/** OverlapShape가 찾은 객체 하나의 정보다. 소유 객체가 삭제되기 전까지만 유효하므로 보관하지 않는다. */
struct OverlapResult
{
	// 겹친 콜라이더의 소유 객체다. nullptr이 아니다.
	GameObject* gameObject = nullptr;
	// 이 객체의 겹친 콜라이더 중 하나라도 질의 채널에 Block으로 응답하면 true다.
	bool blocking = false;
};
