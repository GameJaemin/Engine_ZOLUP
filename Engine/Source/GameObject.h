#pragma once

#include "Component/Component.h"
#include "ObjectID.h"
#include "TickFunction.h"

#include <concepts>
#include <memory>
#include <string>
#include <vector>

class TransformComponent;
class World;

class GameObject
{
	// 생성과 소멸
public:
	/**
	 * TransformComponent를 기본 부착한다.
	 * 월드는 이 객체보다 오래 살아 있어야 한다. 생성과 등록은 별개다.
	 */
	explicit GameObject(World& targetWorld);
	virtual ~GameObject();

	GameObject(const GameObject&) = delete;
	GameObject& operator=(const GameObject&) = delete;
	GameObject(GameObject&&) = delete;
	GameObject& operator=(GameObject&&) = delete;

	// 이름
public:
	/** 객체의 수명 동안 표시용 이름을 빌려준다. */
	const std::string& GetName() const;

	/** 표시용 이름을 바꾼다. 다른 객체와 같은 이름을 쓸 수 있다. */
	void SetName(std::string newName);

private:
	std::string name = "GameObject";

	// 에디터 폴더
public:
	/** Hierarchy에서 이 객체를 묶어 보여 줄 폴더 경로다. /로 구분하고 빈 문자열은 폴더 없음이다. 게임 실행에는 쓰지 않는다. */
	const std::string& GetFolderPath() const { return folderPath; }

	/** 폴더 경로를 바꾼다. 부모가 있는 객체는 부모를 따라가므로 바꾸지 않고 false를 반환한다. */
	bool SetFolderPath(std::string newFolderPath);

private:
	// 루트 객체에만 값이 있다. 부모가 생기면 SetParent가 비운다.
	std::string folderPath;

	// 활성 상태
public:
	/** 이 객체 자신의 값이다. 부모가 꺼져 있으면 true여도 동작하지 않는다. */
	bool IsActiveSelf() const { return isActiveSelf; }

	/** 자신과 모든 조상이 켜져 있으면 true다. 갱신, 렌더링, 충돌은 이 값으로 판단한다. */
	bool IsActiveInHierarchy() const;

	/**
	 * 자신의 값만 바꾼다. 자손의 값은 그대로 둔다.
	 * 플레이 중에 켜져서 아직 BeginPlay를 받지 않은 자신과 자손은 이 호출 안에서 받는다. 꺼도 EndPlay는 부르지 않는다.
	 */
	void SetActive(bool active);

private:
	bool isActiveSelf = true;

	// 게임 화면 숨김
public:
	/** 이 객체 자신의 값이다. 조상이 숨겨져 있으면 false여도 그리지 않는다. */
	bool IsHiddenInGameSelf() const { return isHiddenInGameSelf; }

	/** 자신과 모든 조상이 켜져 있고 숨겨져 있지 않으면 true다. 그리기, 그림자, 조명 수집은 이 값으로 판단한다. */
	bool IsVisibleInHierarchy() const;

	/**
	 * 자신의 값만 바꾼다. 숨기면 자신과 자손을 그리지 않지만 갱신, 입력, 물리, 소리는 그대로 돈다.
	 * 저장하지 않는 실행 중 값이며 처음 값은 false다.
	 */
	void SetHiddenInGame(bool hidden) { isHiddenInGameSelf = hidden; }

private:
	bool isHiddenInGameSelf = false;

	// 식별자
public:
	/** 등록 전에는 무효 ID다. World에 등록된 뒤에는 바뀌지 않는다. */
	const ObjectID& GetObjectID() const { return objectID; }

	/**
	 * World가 등록 직전에 호출한다. 게임 코드에서 직접 호출하지 않는다.
	 * 입력이 무효이거나 이미 유효한 ID가 있으면 기존 값을 유지하고 false를 반환한다.
	 */
	bool SetObjectID(const ObjectID& newObjectID);

private:
	ObjectID objectID;

	// 소속 월드
public:
	World& GetWorld();
	const World& GetWorld() const;

private:
	World& world;

	// 생성 상태
public:
	/** World::AddGameObjectDeferred로 등록되고 아직 World::FinishSpawning을 받지 않았으면 true다. 이 동안에는 BeginPlay를 받지 않는다. */
	bool IsSpawning() const { return isSpawning; }

	/** 소속 World가 지연 등록과 FinishSpawning에서 호출한다. */
	void SetSpawning(bool spawning);

private:
	bool isSpawning = false;

	// 삭제 상태
public:
	/**
	 * 자신과 자손의 파괴를 소속 World에 요청한다.
	 * 요청을 접수했거나 이미 대기 중이면 true를 반환한다.
	 * 미등록 객체이거나 World가 파괴를 처리 중이면 false를 반환한다.
	 */
	bool Destroy();

	/** 이 객체의 삭제 요청이 접수되었으면 true를 반환한다. */
	bool IsPendingDestroy() const { return isPendingDestroy; }

	/** 소속 World가 삭제 요청을 등록할 때 호출한다. */
	void SetPendingDestroy(bool pendingDestroy);

	/**
	 * World가 파괴 대기 객체의 계층과 등록을 해제하기 전에 한 번 호출한다.
	 * 파생 타입은 이 시점에 부모, 자식 및 컴포넌트를 조회하고 게임 상태나 외부 연결을 정리할 수 있다.
	 * 기반 구현은 비어 있다. 게임 코드에서 이 함수를 직접 호출하지 않는다.
	 */
	virtual void OnDestroying() noexcept;

private:
	bool isPendingDestroy = false;

	// 부모와 자식
public:
	/**
	 * 같은 World에 등록된 객체끼리 연결한다. nullptr는 연결 해제다.
	 * 성공하면 true를 반환한다. 등록 조건 위반이나 순환은 기존 관계를 유지하고 false를 반환한다.
	 * 이 객체나 새 부모가 삭제 예정이면 새 연결은 거절한다. 연결을 해제해도 삭제 요청은 유지된다.
	 * 새 부모에 연결되면 폴더 경로를 비운다.
	 * 플레이 중에 켜진 자리로 옮겨져 아직 BeginPlay를 받지 않은 자신과 자손은 이 호출 안에서 받는다.
	 * 할당 실패 시 기존 관계를 유지하고 예외를 전파한다.
	 */
	bool SetParent(GameObject* newParent);

	/** 부모를 빌려준다. 부모가 없으면 nullptr를 반환한다. */
	GameObject* GetParent() { return parent; }
	const GameObject* GetParent() const { return parent; }

	/**
	 * 직계 자식 목록을 빌려준다. 목록이 바뀌면 원소 참조와 반복자가 무효화될 수 있다.
	 * 기존 호출과의 호환을 위해 const 객체에서도 자식 포인터는 수정 가능한 객체를 가리킨다.
	 */
	const std::vector<GameObject*>& GetChildren() const { return children; }

private:
	// World가 소유한 객체를 가리키는 비소유 참조다.
	GameObject* parent = nullptr;
	std::vector<GameObject*> children;

	// 컴포넌트
public:
	/**
	 * 소유권을 받아 등록하고 이 객체를 소속으로 설정한 뒤 컴포넌트의 OnRegister를 호출한다.
	 * 이 객체가 이미 BeginPlay를 받았으면 컴포넌트의 BeginPlay도 바로 호출한다. 값은 붙이기 전에 채운다.
	 * 반환 포인터는 이 객체의 수명 동안만 빌려 쓴다.
	 * 빈 입력은 nullptr를 반환한다.
	 */
	Component* AddComponent(std::unique_ptr<Component> newComponent);

	/**
	 * component를 이 객체에서 떼고 파괴한다. BeginPlay를 받았으면 먼저 EndPlay를 부르고, 파괴 직전에 World의 컴포넌트 제거 구독자에게 알린다.
	 * nullptr, TransformComponent, 이 객체에 붙어 있지 않은 컴포넌트면 false를 반환한다.
	 * GetComponents 순회 중에는 호출하지 않는다. Tick 안에서는 부를 수 있지만 자기 자신을 떼면 그 뒤 멤버를 쓰지 않는다.
	 */
	bool RemoveComponent(Component* component);

	/** 생성자가 처음 붙이는 TransformComponent를 빌려준다. 떼어 낼 수 없어 항상 있으며 이 객체의 수명 동안 유효하다. */
	TransformComponent& GetTransformComponent();
	const TransformComponent& GetTransformComponent() const;

	/**
	 * 붙은 컴포넌트를 추가 순서대로 확인해 T 타입인 첫 번째를 빌려준다. 없으면 nullptr이다.
	 * 반환 포인터는 이 객체의 수명 동안만 유효하다.
	 */
	template <typename T>
		requires std::derived_from<T, Component>
	T* GetComponent();

	template <typename T>
		requires std::derived_from<T, Component>
	const T* GetComponent() const;

	/**
	 * 기본 TransformComponent를 포함한 소유 목록을 부착 순서대로 빌려준다.
	 * 컨테이너 자체는 이 GameObject의 수명 동안 유효하다.
	 * 컴포넌트 추가나 제거 시 원소 참조와 반복자가 무효화될 수 있다.
	 * 컴포넌트 포인터는 해당 컴포넌트의 파괴 전까지만 유효하다.
	 * const는 컨테이너에 적용되며 내부 Component는 수정할 수 있다.
	 * 순회 중 컴포넌트 목록의 구조를 변경하지 않는다.
	 */
	const std::vector<std::unique_ptr<Component>>& GetComponents() const noexcept { return components; }

private:
	std::vector<std::unique_ptr<Component>> components;

	// 플레이 시작과 끝
public:
	/**
	 * World가 BeginPlay를 넘길 때 호출한다. 게임 코드에서 직접 호출하지 않는다.
	 * 이미 받았거나 받는 중이면 아무것도 하지 않는다. 받는 중에 켜고 끄기를 반복하면 다시 불릴 수 있어서다.
	 */
	void DispatchBeginPlay();

	/**
	 * World가 플레이를 시작한 뒤 이 객체의 첫 Tick 전에 한 번 호출한다. 편집 중인 World에서는 호출하지 않는다.
	 * 기반 구현은 아직 받지 않은 컴포넌트에 BeginPlay를 넘긴다. 재정의한 타입은 기반 함수를 호출한다.
	 */
	virtual void BeginPlay();

	/**
	 * BeginPlay를 받은 객체가 삭제되거나 플레이가 끝날 때 한 번 호출한다.
	 * 기반 구현은 BeginPlay를 받은 컴포넌트에 EndPlay를 넘긴다. 재정의한 타입은 기반 함수를 호출한다.
	 */
	virtual void EndPlay();

	/** BeginPlay를 받았고 아직 EndPlay를 받지 않았으면 true다. 받는 중에는 false다. */
	bool HasBegunPlay() const { return beginPlayState == BeginPlayState::HasBegunPlay; }

	/** BeginPlay를 받는 중이면 true다. */
	bool IsBeginningPlay() const { return beginPlayState == BeginPlayState::BeginningPlay; }

private:
	enum class BeginPlayState
	{
		HasNotBegunPlay,
		// DispatchBeginPlay가 가상 BeginPlay를 부르는 동안이다.
		BeginningPlay,
		HasBegunPlay,
	};
	BeginPlayState beginPlayState = BeginPlayState::HasNotBegunPlay;

	// 갱신
public:
	/**
	 * World가 primaryTick을 통해 이 객체의 단계에 호출한다. deltaTime는 초 단위다. 기반 구현은 비어 있다.
	 * 재정의한 타입은 생성자에서 primaryTick.canEverTick을 true로 정한다. 컴포넌트는 각자의 primaryTick을 따른다.
	 */
	virtual void Tick(float deltaTime);

	/** 이 객체의 Tick 설정이다. 단계는 primaryTick.tickGroup이고 기본은 PrePhysics다. */
	GameObjectTickFunction primaryTick;
};

template <typename T>
	requires std::derived_from<T, Component>
T* GameObject::GetComponent()
{
	for (const std::unique_ptr<Component>& component : components)
	{
		if (T* found = dynamic_cast<T*>(component.get()))
		{
			return found;
		}
	}
	return nullptr;
}

template <typename T>
	requires std::derived_from<T, Component>
const T* GameObject::GetComponent() const
{
	for (const std::unique_ptr<Component>& component : components)
	{
		if (const T* found = dynamic_cast<const T*>(component.get()))
		{
			return found;
		}
	}
	return nullptr;
}
