#include "TickFunction.h"

#include "Component/Component.h"
#include "GameObject.h"

#include <cassert>

TickFunction::~TickFunction()
{
	assert(!isRegistered && "등록을 풀지 않은 TickFunction이 파괴됐다.");
}

void GameObjectTickFunction::ExecuteTick(float deltaTime)
{
	if (target->IsPendingDestroy() || !target->IsActiveInHierarchy()) { return; }

	target->Tick(deltaTime);
}

void ComponentTickFunction::ExecuteTick(float deltaTime)
{
	// 컴포넌트는 소속 객체가 삭제 예정이거나 꺼져 있으면 받지 않는다.
	if (!target->IsOwnerActive() || target->GetGameObject()->IsPendingDestroy()) { return; }

	target->Tick(deltaTime);
}
