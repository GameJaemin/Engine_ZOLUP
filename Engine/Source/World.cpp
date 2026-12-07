#include "World.h"

#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "GameObject.h"
#include "Renderer/RenderScene.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace
{
	// 무작위 ID가 연속으로 겹칠 확률은 사실상 0이다. 그래도 Generate가 같은 값을 계속 돌려주는 고장에서
	// 무한 반복하지 않도록 횟수를 제한한다.
	constexpr int MaxObjectIDGenerateAttempts = 8;
}

World::World()
	: renderScene(std::make_unique<RenderScene>())
{
}
World::~World()
{
	// 플레이 중에 파괴되어도 BeginPlay를 받은 객체가 EndPlay를 받게 한다. ID 조회가 되도록 인덱스를 비우기 전에 부른다.
	EndPlay();

	// 객체 파괴 도중 들어오는 ID 조회가 파괴 중인 객체를 돌려주지 않게 인덱스를 먼저 비운다.
	gameObjectsByID.clear();
}

InputDispatcher& World::GetInputDispatcher()
{
	return inputDispatcher;
}

void World::ReleaseInput()
{
	input.ClearFrameEvents();
	input.ReleaseAllKeys();
	input.ResetMouseInput();
}

RenderScene& World::GetRenderScene()
{
	return *renderScene;
}

JoltPhysicsScene& World::GetPhysicsScene()
{
	return physicsScene;
}

GameObject* World::AddGameObject(std::unique_ptr<GameObject> newGameObject)
{
	for (int attempt = 0; attempt < MaxObjectIDGenerateAttempts; ++attempt)
	{
		const ObjectID objectID = ObjectID::Generate();
		if (!objectID.IsValid()) { return nullptr; }

		// 이 World에 이미 있는 ID면 다시 만든다.
		if (gameObjectsByID.contains(objectID)) { continue; }

		return AddGameObject(std::move(newGameObject), objectID);
	}

	// 정해진 횟수 안에 겹치지 않는 ID를 얻지 못했다.
	return nullptr;
}

GameObject* World::AddGameObject(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID)
{
	if (newGameObject == nullptr) { return nullptr; }
	if (&newGameObject->GetWorld() != this) { return nullptr; }
	if (!objectID.IsValid() || newGameObject->GetObjectID().IsValid()) { return nullptr; }

	// 할당 실패 예외가 목록과 인덱스를 어긋나게 하지 않도록 목록 공간을 인덱스 등록보다 먼저 확보한다.
	if (gameObjects.size() == gameObjects.capacity())
	{
		gameObjects.reserve(std::max<std::size_t>(gameObjects.capacity() * 2, 1));
	}

	GameObject* gameObject = newGameObject.get();
	// 저장이나 복제에서 온 ID가 이미 있으면 데이터 손상이나 중복 등록이므로 다시 발급하지 않고 거절한다.
	if (!gameObjectsByID.emplace(objectID, gameObject).second) { return nullptr; }

	gameObject->SetObjectID(objectID);
	// 공간을 확보했으므로 여기서는 실패하지 않는다.
	gameObjects.push_back(std::move(newGameObject));

	// 플레이 중이면 등록이 끝난 이 자리에서 바로 받는다.
	if (hasBegunPlay) { BeginPlayGameObject(*gameObject); }
	return gameObject;
}

GameObject* World::CreateGameObject(const std::optional<std::string>& name, const Transform& transform)
{
	std::unique_ptr<GameObject> object = std::make_unique<GameObject>(*this);
	if (name.has_value())
	{
		object->SetName(*name);
	}
	object->GetComponent<TransformComponent>()->SetTransform(transform);
	// World가 객체를 소유하고 호출부에는 빌린 포인터를 돌려준다.
	return AddGameObject(std::move(object));
}

bool World::DestroyGameObject(GameObject* gameObject)
{
	if (isDestroyingPendingGameObjects || !ContainsGameObject(gameObject)) { return false; }
	if (gameObject->IsPendingDestroy()) { return true; }

	std::vector<GameObject*> targets{ gameObject };
	for (std::size_t index = 0; index < targets.size(); ++index)
	{
		for (GameObject* child : targets[index]->GetChildren())
		{
			if (!child->IsPendingDestroy())
			{
				targets.push_back(child);
			}
		}
	}

	// 모든 공간을 확보한 뒤 상태를 바꿔 요청 일부만 접수되는 일을 막는다.
	pendingDestroyGameObjects.reserve(pendingDestroyGameObjects.size() + targets.size());
	for (GameObject* target : targets)
	{
		target->SetPendingDestroy(true);
		pendingDestroyGameObjects.push_back(target);
	}

	return true;
}

void World::DestroyPendingGameObjects()
{
	if (isDestroyingPendingGameObjects || pendingDestroyGameObjects.empty()) { return; }

	// EndPlay 안에서 다른 객체의 삭제를 요청하면 대기 목록이 늘어난다. 그것까지 받도록 번호로 돈다.
	for (std::size_t index = 0; index < pendingDestroyGameObjects.size(); ++index)
	{
		GameObject* target = pendingDestroyGameObjects[index];
		if (target->HasBegunPlay()) { EndPlayGameObject(*target); }
	}

	std::vector<std::unique_ptr<GameObject>> removedObjects;
	removedObjects.reserve(pendingDestroyGameObjects.size());

	isDestroyingPendingGameObjects = true;
	NotifyGameObjectsDestroying();

	for (GameObject* target : pendingDestroyGameObjects)
	{
		target->OnDestroying();
	}

	for (GameObject* target : pendingDestroyGameObjects)
	{
		target->SetParent(nullptr);
	}

	// 소멸자가 실행되기 전에 계층과 등록 목록을 정리한다.
	for (std::unique_ptr<GameObject>& entry : gameObjects)
	{
		if (std::ranges::find(pendingDestroyGameObjects, entry.get()) != pendingDestroyGameObjects.end())
		{
			gameObjectsByID.erase(entry->GetObjectID());
			removedObjects.push_back(std::move(entry));
		}
	}
	std::erase(gameObjects, nullptr);
	pendingDestroyGameObjects.clear();
	removedObjects.clear();

	const auto firstUnsubscribed = std::ranges::remove(destroyingSubscriptions, std::uint64_t{ 0 }, &GameObjectDestroyingSubscription::id).begin();
	destroyingSubscriptions.erase(firstUnsubscribed, destroyingSubscriptions.end());
	isDestroyingPendingGameObjects = false;
}

std::uint64_t World::SubscribeGameObjectDestroying(std::function<void(const GameObject&)> callback)
{
	if (isDestroyingPendingGameObjects || !callback || nextDestroyingSubscriptionId == 0) { return 0; }

	const std::uint64_t subscriptionId = nextDestroyingSubscriptionId;
	destroyingSubscriptions.push_back({ subscriptionId, std::move(callback) });
	++nextDestroyingSubscriptionId;
	return subscriptionId;
}

void World::UnsubscribeGameObjectDestroying(std::uint64_t subscriptionId)
{
	if (subscriptionId == 0) { return; }

	const auto subscription = std::ranges::find(destroyingSubscriptions, subscriptionId, &GameObjectDestroyingSubscription::id);
	if (subscription == destroyingSubscriptions.end()) { return; }

	if (isDestroyingPendingGameObjects)
	{
		// 실행 중인 콜백과 반복자가 유효하도록 순회가 끝날 때까지 자리만 유지한다.
		subscription->id = 0;
		return;
	}

	destroyingSubscriptions.erase(subscription);
}

bool World::ContainsGameObject(const GameObject* gameObject) const
{
	if (gameObject == nullptr) { return false; }

	// 등록된 객체는 자기 ID로 인덱스에 들어 있다. 미등록 객체는 무효 ID라 찾지 못하고,
	// 다른 World의 같은 ID 객체는 주소가 달라 걸러진다.
	const auto found = gameObjectsByID.find(gameObject->GetObjectID());
	return found != gameObjectsByID.end() && found->second == gameObject;
}

GameObject* World::FindGameObject(const ObjectID& objectID)
{
	const auto found = gameObjectsByID.find(objectID);
	if (found == gameObjectsByID.end() || found->second->IsPendingDestroy()) { return nullptr; }
	return found->second;
}

const GameObject* World::FindGameObject(const ObjectID& objectID) const
{
	const auto found = gameObjectsByID.find(objectID);
	if (found == gameObjectsByID.end() || found->second->IsPendingDestroy()) { return nullptr; }
	return found->second;
}

std::uint64_t World::SubscribeComponentRemoving(std::function<void(const Component&)> callback)
{
	if (isNotifyingComponentRemoving || !callback || nextComponentRemovingSubscriptionId == 0) { return 0; }

	const std::uint64_t subscriptionId = nextComponentRemovingSubscriptionId;
	componentRemovingSubscriptions.push_back({ subscriptionId, std::move(callback) });
	++nextComponentRemovingSubscriptionId;
	return subscriptionId;
}

void World::UnsubscribeComponentRemoving(std::uint64_t subscriptionId)
{
	if (subscriptionId == 0) { return; }

	const auto subscription = std::ranges::find(componentRemovingSubscriptions, subscriptionId, &ComponentRemovingSubscription::id);
	if (subscription == componentRemovingSubscriptions.end()) { return; }

	if (isNotifyingComponentRemoving)
	{
		// 실행 중인 콜백과 반복자가 유효하도록 순회가 끝날 때까지 자리만 유지한다.
		subscription->id = 0;
		return;
	}

	componentRemovingSubscriptions.erase(subscription);
}

void World::NotifyComponentRemoving(const Component& component) noexcept
{
	isNotifyingComponentRemoving = true;
	for (const ComponentRemovingSubscription& subscription : componentRemovingSubscriptions)
	{
		if (subscription.id == 0) { continue; }

		subscription.callback(component);
	}

	const auto firstUnsubscribed = std::ranges::remove(componentRemovingSubscriptions, std::uint64_t{ 0 }, &ComponentRemovingSubscription::id).begin();
	componentRemovingSubscriptions.erase(firstUnsubscribed, componentRemovingSubscriptions.end());
	isNotifyingComponentRemoving = false;
}

void World::NotifyGameObjectsDestroying() noexcept
{
	for (const GameObject* target : pendingDestroyGameObjects)
	{
		for (const GameObjectDestroyingSubscription& subscription : destroyingSubscriptions)
		{
			if (subscription.id == 0) { continue; }

			subscription.callback(*target);
		}
	}
}

bool World::SetActiveCamera(CameraComponent* camera)
{
	if (camera == nullptr)
	{
		activeCamera = nullptr;
		return true;
	}

	const GameObject* owner = camera->GetGameObject();
	if (owner == nullptr) { return false; }
	if (&owner->GetWorld() != this) { return false; }

	// 월드가 소유한 객체인지 확인한다. 등록 전 객체는 월드보다 먼저 사라질 수 있다.
	if (!ContainsGameObject(owner)) { return false; }

	activeCamera = camera;
	return true;
}

void World::BeginPlay()
{
	if (hasBegunPlay) { return; }

	hasBegunPlay = true;

	// BeginPlay 안에서 객체를 등록하면 목록이 늘어난다. 반복자가 무효가 되지 않게 번호로 돈다.
	for (std::size_t index = 0; index < gameObjects.size(); ++index)
	{
		GameObject* gameObject = gameObjects[index].get();
		// 도는 중에 등록된 객체는 등록될 때 이미 받았다.
		if (gameObject->IsPendingDestroy() || gameObject->HasBegunPlay()) { continue; }

		BeginPlayGameObject(*gameObject);
	}
}

void World::EndPlay()
{
	if (!hasBegunPlay) { return; }

	// 끝나는 중에 등록되는 객체가 BeginPlay를 받지 않게 값을 먼저 바꾼다.
	hasBegunPlay = false;

	// EndPlay 안에서 객체를 등록하면 목록이 늘어난다. 반복자가 무효가 되지 않게 번호로 돈다.
	for (std::size_t index = 0; index < gameObjects.size(); ++index)
	{
		GameObject* gameObject = gameObjects[index].get();
		if (!gameObject->HasBegunPlay()) { continue; }

		EndPlayGameObject(*gameObject);
	}
}

void World::BeginPlayGameObject(GameObject& gameObject)
{
	gameObject.BeginPlay();
	assert(gameObject.HasBegunPlay() && "재정의한 BeginPlay가 GameObject::BeginPlay를 호출하지 않았다.");
}

void World::EndPlayGameObject(GameObject& gameObject)
{
	gameObject.EndPlay();
	assert(!gameObject.HasBegunPlay() && "재정의한 EndPlay가 GameObject::EndPlay를 호출하지 않았다.");
}

void World::Update(float deltaTime)
{
	inputDispatcher.Dispatch(input, deltaTime);

	Tick(deltaTime, TickGroup::PrePhysics);

	if (!physicsScene.Update(deltaTime))
	{
		Log::Write(LogLevel::Warning, "Physics", "Failed to update physics");
	}

	Tick(deltaTime, TickGroup::PostPhysics);

	DestroyPendingGameObjects();
}

void World::Tick(float deltaTime, TickGroup currentTickGroup)
{
	for (const std::unique_ptr<GameObject>& gameObject : gameObjects)
	{
		if (gameObject->IsPendingDestroy()) { continue; }

		if (gameObject->GetTickGroup() == currentTickGroup)
		{
			gameObject->Tick(deltaTime);
		}

		for (const std::unique_ptr<Component>& component : gameObject->GetComponents())
		{
			if (component->GetTickGroup() == currentTickGroup)
			{
				component->Tick(deltaTime);
			}
		}
	}
}

void World::Tick(float deltaTime)
{
	Tick(deltaTime, TickGroup::PrePhysics);
	Tick(deltaTime, TickGroup::PostPhysics);
}
