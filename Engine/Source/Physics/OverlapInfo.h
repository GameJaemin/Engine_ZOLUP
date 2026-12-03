#pragma once

class GameObject;

/** 겹침 하나의 정보다. 전달받은 함수 안에서만 쓰고 보관하지 않는다. */
struct OverlapInfo
{
	// 겹친 상대 콜라이더의 소유 객체다. EndOverlap에서는 곧 삭제될 객체일 수 있다.
	GameObject& otherGameObject;
};
