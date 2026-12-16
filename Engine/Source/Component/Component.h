#pragma once

#include "TickFunction.h"

#include <memory>

class GameObject;

class Component
{
	// 생성과 소멸
public:
	/** 소속 객체가 없는 상태로 생성한다. 부착은 GameObject::AddComponent가 담당한다. */
	Component();
	virtual ~Component();

	Component(const Component&) = delete;
	Component& operator=(const Component&) = delete;
	Component(Component&&) = delete;
	Component& operator=(Component&&) = delete;

	// 소속 객체
public:
	/** 소속 설정 전에는 nullptr를 반환한다. 반환 포인터는 소유권을 갖지 않는다. */
	GameObject* GetGameObject();
	const GameObject* GetGameObject() const;

	/**
	 * 소속 포인터만 설정하며 소유권을 이전하거나 부착하지 않는다.
	 * 대상 객체는 이 컴포넌트보다 오래 살아 있어야 한다.
	 * 부착 후에는 실제 소유 객체와 다른 소속을 설정하지 않는다.
	 */
	void SetGameObject(GameObject* targetGameObject);

	/**
	 * GameObject::AddComponent가 소속을 설정한 직후 한 번 호출한다.
	 * 파생 타입은 소속 World에 필요한 등록을 여기서 한다. 기본 구현은 비어 있다.
	 */
	virtual void OnRegister();

	/** 소속 객체가 있고 그 객체가 계층에서 켜져 있으면 true다. 꺼진 객체의 컴포넌트는 갱신, 그리기, 입력, 물리에 참여하지 않는다. */
	bool IsOwnerActive() const;

	/** 소속 객체가 있고 그 객체가 계층에서 켜져 있으며 숨겨져 있지 않으면 true다. 그리기, 그림자, 조명 수집에 쓴다. */
	bool IsOwnerVisible() const;

private:
	GameObject* gameObject = nullptr;

	// 플레이 시작과 끝
public:
	/**
	 * 소속 World가 플레이를 시작한 뒤 이 컴포넌트의 첫 Tick 전에 한 번 호출한다. 편집 중인 World에서는 호출하지 않는다.
	 * 재정의한 타입은 기반 함수를 호출한다.
	 */
	virtual void BeginPlay();

	/**
	 * BeginPlay를 받은 컴포넌트가 제거되거나 플레이가 끝날 때 한 번 호출한다.
	 * 재정의한 타입은 기반 함수를 호출한다.
	 */
	virtual void EndPlay();

	/** BeginPlay를 받았고 아직 EndPlay를 받지 않았으면 true다. */
	bool HasBegunPlay() const { return hasBegunPlay; }

private:
	bool hasBegunPlay = false;

	// 갱신
public:
	/** 프레임 경과 시간은 초 단위다. 재정의한 타입은 생성자에서 primaryTick.canEverTick을 true로 정한다. */
	virtual void Tick(float deltaTime);

	/** 이 컴포넌트의 Tick 설정이다. 단계는 primaryTick.tickGroup이고 기본은 PrePhysics다. */
	ComponentTickFunction primaryTick;

	// 수명
private:
	// GetAliveFlag는 WeakObjectPtr만 부를 수 있다. WeakObjectPtr는 받은 표시를 바라보기만 하고 소유하지 않는다.
	template <typename> friend class WeakObjectPtr;

	/** 이 컴포넌트가 파괴되면 만료되는 표시를 바라보는 참조를 준다. */
	std::weak_ptr<const void> GetAliveFlag() const;

	// 이 컴포넌트가 살아 있는 동안만 존재하는 표시다. 안의 값은 쓰지 않는다.
	// 이 멤버가 유일한 소유자라서 컴포넌트가 파괴되면 표시도 사라진다.
	const std::shared_ptr<const void> aliveFlag = std::make_shared<char>(0);
};
