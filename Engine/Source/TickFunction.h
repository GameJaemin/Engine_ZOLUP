#pragma once

#include "TickGroup.h"

class Component;
class GameObject;

/**
 * World가 Tick을 부르는 한 단위다. GameObject와 Component가 primaryTick 멤버로 하나씩 가진다.
 * canEverTick과 tickGroup은 소유 타입의 생성자에서 정하고, World가 갱신하는 중에는 바꾸지 않는다.
 */
struct TickFunction
{
	/** 파괴 전에 World 등록이 풀려 있어야 한다. */
	virtual ~TickFunction();

	/** 소유자가 삭제 예정이 아니고 켜져 있으면 소유자의 Tick을 부른다. deltaTime는 초 단위다. */
	virtual void ExecuteTick(float deltaTime) = 0;

	// Tick을 재정의한 타입은 생성자에서 true로 정한다. false면 Tick을 받지 않는다.
	bool canEverTick = false;
	TickGroup tickGroup = TickGroup::PrePhysics;

	// World의 등록 목록에 들어 있으면 true다. World만 바꾼다.
	bool isRegistered = false;
};

/** GameObject::Tick을 부른다. */
struct GameObjectTickFunction final : TickFunction
{
	void ExecuteTick(float deltaTime) override;

	// 이 Tick 함수를 멤버로 가진 객체다. GameObject 생성자가 정한다.
	GameObject* target = nullptr;
};

/** Component::Tick을 부른다. */
struct ComponentTickFunction final : TickFunction
{
	void ExecuteTick(float deltaTime) override;

	// 이 Tick 함수를 멤버로 가진 컴포넌트다. Component 생성자가 정한다.
	Component* target = nullptr;
};
