#include "GameObject.h"

#include "Component/Component.h"
#include "Component/TransformComponent.h"
#include "World.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <utility>

GameObject::GameObject(World& targetWorld)
	: world(targetWorld)
{
	primaryTick.target = this;
	AddComponent(std::make_unique<TransformComponent>());
}

GameObject::~GameObject() = default;

TransformComponent& GameObject::GetTransformComponent()
{
	// 생성자가 첫 칸에 붙이고 RemoveComponent가 떼지 않으므로 찾지 않는다.
	assert(!components.empty() && dynamic_cast<TransformComponent*>(components.front().get()) != nullptr && "첫 컴포넌트가 Transform이 아니다.");
	return static_cast<TransformComponent&>(*components.front());
}

const TransformComponent& GameObject::GetTransformComponent() const
{
	assert(!components.empty() && dynamic_cast<const TransformComponent*>(components.front().get()) != nullptr && "첫 컴포넌트가 Transform이 아니다.");
	return static_cast<const TransformComponent&>(*components.front());
}

const std::string& GameObject::GetName() const
{
	return name;
}

void GameObject::SetName(std::string newName)
{
	name = std::move(newName);
}

bool GameObject::SetFolderPath(std::string newFolderPath)
{
	if (parent != nullptr) { return false; }

	folderPath = std::move(newFolderPath);
	return true;
}

void GameObject::SetActive(bool active)
{
	if (isActiveSelf == active) { return; }

	isActiveSelf = active;
	world.NotifyActiveChanged(*this);
}

bool GameObject::IsActiveInHierarchy() const
{
	for (const GameObject* current = this; current != nullptr; current = current->parent)
	{
		if (!current->isActiveSelf) { return false; }
	}
	return true;
}

bool GameObject::IsVisibleInHierarchy() const
{
	for (const GameObject* current = this; current != nullptr; current = current->parent)
	{
		if (!current->isActiveSelf || current->isHiddenInGameSelf) { return false; }
	}
	return true;
}

bool GameObject::SetObjectID(const ObjectID& newObjectID)
{
	if (!newObjectID.IsValid() || objectID.IsValid()) { return false; }

	objectID = newObjectID;
	return true;
}

World& GameObject::GetWorld()
{
	return world;
}

const World& GameObject::GetWorld() const
{
	return world;
}

bool GameObject::Destroy()
{
	return world.DestroyGameObject(this);
}

void GameObject::SetPendingDestroy(bool pendingDestroy)
{
	isPendingDestroy = pendingDestroy;
}

void GameObject::SetSpawning(bool spawning)
{
	isSpawning = spawning;
}

void GameObject::OnDestroying() noexcept
{
}

bool GameObject::SetParent(GameObject* newParent)
{
	if (newParent == parent) { return true; }

	if (newParent != nullptr)
	{
		if (IsPendingDestroy()) { return false; }

		if (!world.ContainsGameObject(this) || !world.ContainsGameObject(newParent))
		{
			return false;
		}
		if (newParent->IsPendingDestroy()) { return false; }

		const GameObject* ancestor = newParent;
		while (ancestor != nullptr)
		{
			if (ancestor == this) { return false; }

			ancestor = ancestor->parent;
		}

		// 할당에 실패해도 기존 관계가 유지되도록 새 목록에 먼저 추가한다.
		newParent->children.push_back(this);
	}

	if (parent != nullptr)
	{
		std::erase(parent->children, this);
	}

	parent = newParent;
	// 자식은 부모의 폴더를 따라가므로 자기 폴더를 갖지 않는다.
	if (parent != nullptr) { folderPath.clear(); }
	// 부모가 바뀌면 자기와 자손의 월드 행렬도 바뀐다. 부모 기준 값은 그대로 두는 규칙이다.
	GetTransformComponent().UpdateWorldMatrix();
	// 꺼진 부모에서 켜진 자리로 옮기면 켜진 셈이므로 알린다.
	world.NotifyActiveChanged(*this);
	return true;
}

Component* GameObject::AddComponent(std::unique_ptr<Component> newComponent)
{
	if (newComponent == nullptr) { return nullptr; }

	Component* component = newComponent.get();
	components.push_back(std::move(newComponent));
	component->SetGameObject(this);

	// 등록된 객체면 World의 컴포넌트 색인에도 넣는다. 등록 전인 객체는 RegisterGameObject가 한꺼번에 넣는다.
	if (world.ContainsGameObject(this))
	{
		try
		{
			world.componentTypeIndex.Add(*component);
		}
		catch (...)
		{
			// 색인에 넣지 못한 컴포넌트는 붙이지 않은 것으로 되돌린다.
			components.pop_back();
			throw;
		}
	}
	component->OnRegister();

	// 이미 BeginPlay를 받은 객체에 붙인 컴포넌트는 바로 받는다. 받기 전인 객체는 자기 BeginPlay가 넘긴다.
	if (HasBegunPlay())
	{
		component->BeginPlay();
		assert(component->HasBegunPlay() && "재정의한 BeginPlay가 Component::BeginPlay를 호출하지 않았다.");
	}

	return component;
}

bool GameObject::RemoveComponent(Component* component)
{
	// 생성자가 붙이는 Transform은 엔진 곳곳이 항상 있다고 가정하므로 떼지 않는다.
	if (component == nullptr || dynamic_cast<const TransformComponent*>(component) != nullptr) { return false; }

	// 이 객체에 붙어 있지 않은 컴포넌트는 건드리지 않는다.
	if (component->GetGameObject() != this) { return false; }

	// 떼기 전에 플레이를 끝낸다. EndPlay 안에서 컴포넌트를 붙이면 목록이 바뀌므로 위치는 그 뒤에 찾는다.
	if (component->HasBegunPlay())
	{
		component->EndPlay();
		assert(!component->HasBegunPlay() && "재정의한 EndPlay가 Component::EndPlay를 호출하지 않았다.");
	}

	const auto found = std::ranges::find(components, component, &std::unique_ptr<Component>::get);
	if (found == components.end()) { return false; }

	// 목록에서 먼저 꺼낸 뒤 파괴한다. 소멸자가 World 등록을 푸는 동안 다른 코드가 목록에서 이 컴포넌트를 찾지 않게 하기 위해서다.
	std::unique_ptr<Component> removed = std::move(*found);
	components.erase(found);
	// 색인에 없으면(등록 전인 객체) 아무것도 하지 않는다.
	world.componentTypeIndex.Remove(*removed);
	removed.reset();
	return true;
}

void GameObject::DispatchBeginPlay()
{
	if (beginPlayState != BeginPlayState::HasNotBegunPlay) { return; }

	beginPlayState = BeginPlayState::BeginningPlay;
	BeginPlay();
}

void GameObject::BeginPlay()
{
	// BeginPlay 안에서 이 객체에 컴포넌트를 붙이면 목록이 늘어난다. 반복자가 무효가 되지 않게 번호로 돈다.
	for (std::size_t index = 0; index < components.size(); ++index)
	{
		Component* component = components[index].get();
		if (component->HasBegunPlay()) { continue; }

		component->BeginPlay();
		assert(component->HasBegunPlay() && "재정의한 BeginPlay가 Component::BeginPlay를 호출하지 않았다.");
	}

	beginPlayState = BeginPlayState::HasBegunPlay;
}

void GameObject::EndPlay()
{
	for (const std::unique_ptr<Component>& component : components)
	{
		if (!component->HasBegunPlay()) { continue; }

		component->EndPlay();
		assert(!component->HasBegunPlay() && "재정의한 EndPlay가 Component::EndPlay를 호출하지 않았다.");
	}

	beginPlayState = BeginPlayState::HasNotBegunPlay;
}

void GameObject::Tick(float)
{
}
