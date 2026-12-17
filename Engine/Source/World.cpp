#include "World.h"

#include "Audio/AudioSystem.h"
#include "Component/AudioListenerComponent.h"
#include "Component/AudioComponent.h"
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

World::World(WorldType type)
	: worldType(type)
	, renderScene(std::make_unique<RenderScene>())
{
}
World::~World()
{
	// 플레이 중에 파괴되어도 BeginPlay를 받은 객체가 EndPlay를 받게 한다. ID 조회가 되도록 인덱스를 비우기 전에 부른다.
	EndPlay();

	// 이 월드의 재생을 모두 정리한다. 컴포넌트를 거치지 않은 재생도 함께 정리된다.
	if (audioSystem != nullptr) { audioSystem->ReleaseSoundGroup(soundGroup); }

	// 객체 파괴 도중 들어오는 ID 조회가 파괴 중인 객체를 돌려주지 않게 인덱스를 먼저 비운다.
	gameObjectsByID.clear();
	// 같은 이유로 컴포넌트 색인도 비운다. 이후 객체 소멸 중 RemoveComponent의 빼기는 아무것도 하지 않는다.
	componentTypeIndex.Clear();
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
	// 위젯은 다음 입력을 받을 수 없으므로 가진 버튼과 hover를 끝낸다.
	widgetLayer.ReleaseMouseInput();
}

RenderScene& World::GetRenderScene()
{
	return *renderScene;
}

JoltPhysicsScene& World::GetPhysicsScene()
{
	return physicsScene;
}

void World::SetAudioSystem(AudioSystem* newAudioSystem)
{
	if (audioSystem != nullptr) { audioSystem->ReleaseSoundGroup(soundGroup); }

	audioSystem = newAudioSystem;
	soundGroup = audioSystem != nullptr ? audioSystem->CreateSoundGroup() : SoundGroupID{};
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
	GameObject* gameObject = RegisterGameObject(std::move(newGameObject), objectID);
	// 플레이 중이면 등록이 끝난 이 자리에서 바로 받는다. 꺼진 객체는 처음 켜질 때 받는다.
	if (gameObject != nullptr && hasBegunPlay && gameObject->IsActiveInHierarchy()) { BeginPlayGameObject(*gameObject); }
	return gameObject;
}

GameObject* World::AddGameObjectDeferred(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID)
{
	GameObject* gameObject = RegisterGameObject(std::move(newGameObject), objectID);
	if (gameObject != nullptr) { gameObject->SetSpawning(true); }
	return gameObject;
}

void World::FinishSpawning(GameObject& root)
{
	if (!ContainsGameObject(&root)) { return; }

	// 꺼진 자손도 표시를 꺼야 나중에 켜질 때 받으므로 활성과 상관없이 모두 돈다.
	std::vector<GameObject*> targets{ &root };
	for (std::size_t index = 0; index < targets.size(); ++index)
	{
		targets[index]->SetSpawning(false);
		const std::vector<GameObject*>& children = targets[index]->GetChildren();
		targets.insert(targets.end(), children.begin(), children.end());
	}

	if (hasBegunPlay) { BeginPlaySubtree(root); }
}

GameObject* World::RegisterGameObject(std::unique_ptr<GameObject> newGameObject, const ObjectID& objectID)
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
	const bool registeredByID = gameObjectsByID.emplace(objectID, gameObject).second;
	if (!registeredByID) { return nullptr; }

	// 컴포넌트 색인에 넣다가 할당이 실패하면 넣은 것과 ID 등록을 되돌려 등록 전 상태로 둔다.
	const std::vector<std::unique_ptr<Component>>& components = gameObject->GetComponents();
	std::size_t indexedCount = 0;
	try
	{
		for (; indexedCount < components.size(); ++indexedCount) { componentTypeIndex.Add(*components[indexedCount]); }
	}
	catch (...)
	{
		for (std::size_t i = 0; i < indexedCount; ++i) { componentTypeIndex.Remove(*components[i]); }
		gameObjectsByID.erase(objectID);
		throw;
	}

	gameObject->SetObjectID(objectID);
	// 공간을 확보했으므로 여기서는 실패하지 않는다.
	gameObjects.push_back(std::move(newGameObject));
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
			for (const std::unique_ptr<Component>& component : entry->GetComponents()) { componentTypeIndex.Remove(*component); }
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

void World::OpenLevel(std::string levelPath, std::string options)
{
	pendingOpenRequest = LevelOpenRequest{ std::move(levelPath), std::move(options) };
}

std::optional<LevelOpenRequest> World::TakePendingOpenRequest()
{
	return std::exchange(pendingOpenRequest, std::nullopt);
}

std::uint64_t World::SubscribeOpenLevelFailed(std::function<void(const LevelOpenRequest&)> callback)
{
	if (isNotifyingOpenLevelFailed || !callback || nextOpenLevelFailedSubscriptionId == 0) { return 0; }

	const std::uint64_t subscriptionId = nextOpenLevelFailedSubscriptionId++;
	openLevelFailedSubscriptions.push_back({ subscriptionId, std::move(callback) });
	return subscriptionId;
}

void World::UnsubscribeOpenLevelFailed(std::uint64_t subscriptionId)
{
	if (subscriptionId == 0) { return; }

	const auto subscription = std::ranges::find(openLevelFailedSubscriptions, subscriptionId, &OpenLevelFailedSubscription::id);
	if (subscription == openLevelFailedSubscriptions.end()) { return; }

	// 실행 중인 콜백과 반복자가 유효하도록 알림이 끝날 때까지 자리만 유지한다.
	if (isNotifyingOpenLevelFailed) { subscription->id = 0; }
	else { openLevelFailedSubscriptions.erase(subscription); }
}

void World::NotifyOpenLevelFailed(const LevelOpenRequest& request)
{
	isNotifyingOpenLevelFailed = true;
	for (const OpenLevelFailedSubscription& subscription : openLevelFailedSubscriptions)
	{
		if (subscription.id != 0) { subscription.callback(request); }
	}
	isNotifyingOpenLevelFailed = false;
	std::erase_if(openLevelFailedSubscriptions, [](const OpenLevelFailedSubscription& subscription) { return subscription.id == 0; });
}

std::uint64_t World::SubscribeGui(std::function<void()> callback)
{
	if (isDrawingGui || !callback || nextGuiSubscriptionId == 0) { return 0; }

	const std::uint64_t subscriptionId = nextGuiSubscriptionId++;
	guiSubscriptions.push_back({ subscriptionId, std::move(callback) });
	return subscriptionId;
}

void World::UnsubscribeGui(std::uint64_t subscriptionId)
{
	if (subscriptionId == 0) { return; }

	const auto subscription = std::ranges::find(guiSubscriptions, subscriptionId, &GuiSubscription::id);
	if (subscription == guiSubscriptions.end()) { return; }

	// 실행 중인 콜백과 반복자가 유효하도록 알림이 끝날 때까지 자리만 유지한다.
	if (isDrawingGui) { subscription->id = 0; }
	else { guiSubscriptions.erase(subscription); }
}

void World::DrawGui()
{
	isDrawingGui = true;
	for (const GuiSubscription& subscription : guiSubscriptions)
	{
		if (subscription.id != 0) { subscription.callback(); }
	}
	isDrawingGui = false;
	std::erase_if(guiSubscriptions, [](const GuiSubscription& subscription) { return subscription.id == 0; });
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

bool World::SetDefaultCamera(CameraComponent* camera)
{
	if (camera == nullptr)
	{
		defaultCamera = nullptr;
		return true;
	}
	if (!IsCameraInThisWorld(*camera)) { return false; }

	defaultCamera = camera;
	return true;
}

bool World::PushCamera(const void* owner, CameraComponent* camera)
{
	if (camera == nullptr || !IsCameraInThisWorld(*camera)) { return false; }

	cameraRequests.push_back({ owner, camera });
	return true;
}

void World::RemoveCameras(const void* owner)
{
	std::erase_if(cameraRequests, [owner](const CameraRequest& request) { return request.owner == owner; });
}

CameraComponent* World::GetActiveCamera()
{
	for (auto request = cameraRequests.rbegin(); request != cameraRequests.rend(); ++request)
	{
		if (CameraComponent* camera = request->camera.Get()) { return camera; }
	}
	return defaultCamera;
}

const CameraComponent* World::GetActiveCamera() const
{
	for (auto request = cameraRequests.rbegin(); request != cameraRequests.rend(); ++request)
	{
		if (const CameraComponent* camera = request->camera.Get()) { return camera; }
	}
	return defaultCamera;
}

bool World::IsRequestedCameraActive() const
{
	// GetActiveCamera와 같은 규칙: 카메라가 지워지지 않은 요청이 하나라도 있으면 그 카메라를 쓴다.
	return std::ranges::any_of(cameraRequests, [](const CameraRequest& request) { return request.camera.Get() != nullptr; });
}

bool World::IsCameraInThisWorld(const CameraComponent& camera) const
{
	const GameObject* owner = camera.GetGameObject();
	if (owner == nullptr) { return false; }
	if (&owner->GetWorld() != this) { return false; }

	// 월드가 소유한 객체인지 확인한다. 등록 전 객체는 월드보다 먼저 사라질 수 있다.
	return ContainsGameObject(owner);
}

void World::RegisterAudioListener(AudioListenerComponent* listener)
{
	if (listener == nullptr || std::ranges::find(audioListeners, listener) != audioListeners.end()) { return; }

	audioListeners.push_back(listener);
	if (audioListeners.size() == 2)
	{
		Log::Write(LogLevel::Warning, "Audio", "World has more than one AudioListenerComponent; the first active one is used");
	}
}

void World::UnregisterAudioListener(AudioListenerComponent* listener)
{
	std::erase(audioListeners, listener);
}

const AudioListenerComponent* World::FindAudioListener() const
{
	const auto found = std::ranges::find_if(audioListeners, [](const AudioListenerComponent* listener) { return listener->IsOwnerActive(); });
	return found != audioListeners.end() ? *found : nullptr;
}

void World::BeginPlay()
{
	if (hasBegunPlay) { return; }

	hasBegunPlay = true;

	// BeginPlay 안에서 객체를 등록하면 목록이 늘어난다. 반복자가 무효가 되지 않게 번호로 돈다.
	for (std::size_t index = 0; index < gameObjects.size(); ++index)
	{
		GameObject* gameObject = gameObjects[index].get();
		// 도는 중에 등록된 객체는 등록될 때 이미 받았다. 꺼진 객체는 처음 켜질 때, 생성 중인 객체는 FinishSpawning 때 받는다.
		if (gameObject->IsPendingDestroy() || gameObject->HasBegunPlay() || gameObject->IsSpawning()
			|| !gameObject->IsActiveInHierarchy()) { continue; }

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
	// 받는 중에 다시 들어온 호출은 DispatchBeginPlay가 돌려보낸다. 바깥 호출이 끝나면 받은 상태다.
	if (gameObject.IsBeginningPlay()) { return; }

	gameObject.DispatchBeginPlay();
	assert(gameObject.HasBegunPlay() && "재정의한 BeginPlay가 GameObject::BeginPlay를 호출하지 않았다.");
	RegisterTickFunction(gameObject.primaryTick);
}

void World::EndPlayGameObject(GameObject& gameObject)
{
	UnregisterTickFunction(gameObject.primaryTick);
	gameObject.EndPlay();
	assert(!gameObject.HasBegunPlay() && "재정의한 EndPlay가 GameObject::EndPlay를 호출하지 않았다.");
}

void World::NotifyActiveChanged(GameObject& gameObject)
{
	// 등록 전 객체(복원 중 SetActive 등)는 등록할 때 AddGameObject가 처리한다.
	if (!hasBegunPlay || !ContainsGameObject(&gameObject)) { return; }

	// 꺼졌으면 자신과 자손의 소리를 멈춘다. 다시 켜도 자동으로 재생하지 않는다.
	if (!gameObject.IsActiveInHierarchy())
	{
		std::vector<GameObject*> targets{ &gameObject };
		for (std::size_t index = 0; index < targets.size(); ++index)
		{
			GameObject* target = targets[index];
			for (const std::unique_ptr<Component>& component : target->GetComponents())
			{
				if (auto* audio = dynamic_cast<AudioComponent*>(component.get())) { audio->Stop(); }
			}

			const std::vector<GameObject*>& children = target->GetChildren();
			targets.insert(targets.end(), children.begin(), children.end());
		}
		return;
	}

	BeginPlaySubtree(gameObject);
}

void World::BeginPlaySubtree(GameObject& root)
{
	// 부모를 먼저 받게 하려고 앞에서부터 꺼낸다. BeginPlay 안에서 자식이 늘 수 있어 꺼낼 때 자식 목록을 복사한다.
	std::vector<GameObject*> targets{ &root };
	for (std::size_t index = 0; index < targets.size(); ++index)
	{
		GameObject* target = targets[index];
		// BeginPlay가 계층을 바꿀 수 있으므로 대상마다 지금 실제로 켜져 있는지 본다.
		// 꺼졌으면 그 아래도 켜지지 않았으므로 내려가지 않는다. 생성 중인 객체와 그 아래는 FinishSpawning이 시작한다.
		if (target->IsPendingDestroy() || target->IsSpawning() || !target->IsActiveInHierarchy()) { continue; }

		if (!target->HasBegunPlay()) { BeginPlayGameObject(*target); }

		const std::vector<GameObject*>& children = target->GetChildren();
		targets.insert(targets.end(), children.begin(), children.end());
	}
}

void World::Update(float deltaTime)
{
	deltaTime = std::min(deltaTime, MaxDeltaTime);

#ifndef NDEBUG
	for (const std::unique_ptr<GameObject>& gameObject : gameObjects)
	{
		// 생성 중인 객체는 만든 호출 흐름 안에서 끝나야 한다. 남아 있으면 FinishSpawning을 빠뜨린 것이다.
		assert((gameObject->IsPendingDestroy() || !gameObject->IsSpawning()) && "FinishSpawning을 부르지 않은 객체가 있다.");
	}
#endif

	inputDispatcher.Dispatch(input, deltaTime);

	Tick(deltaTime, TickGroup::PrePhysics);

	if (!physicsScene.Update(deltaTime))
	{
		Log::Write(LogLevel::Warning, "Physics", "Failed to update physics");
	}

	Tick(deltaTime, TickGroup::PostPhysics);

	DestroyPendingGameObjects();

	// 갱신하지 않는 World(편집 중, 일시정지)의 파티클은 시간이 쌓이지 않아 멈춘다.
	renderScene->AdvanceParticleTime(deltaTime);
}

void World::Tick(float deltaTime, TickGroup currentTickGroup)
{
	assert(!isTicking && "Tick 안에서 같은 World의 Tick을 다시 불렀다.");
	std::vector<TickFunction*>& functions = tickFunctionsByGroup[static_cast<std::size_t>(currentTickGroup)];

	isTicking = true;
	// 도는 중에 등록된 것은 끝에 붙는다. 한 바퀴가 끝나면 새로 붙은 것만 다시 돈다.
	std::size_t begin = 0;
	for (int wave = 0; begin < functions.size(); ++wave)
	{
		if (wave == MaxTickWaves)
		{
			Log::Write(LogLevel::Warning, "World", "Too many tick functions were registered during Tick");
			break;
		}

		const std::size_t end = functions.size();
		for (std::size_t index = begin; index < end; ++index)
		{
			// 등록으로 목록 주소가 바뀔 수 있어 번호로 다시 읽는다. 해제된 자리는 nullptr다.
			if (TickFunction* tickFunction = functions[index]) { tickFunction->ExecuteTick(deltaTime); }
		}
		begin = end;
	}
	isTicking = false;

	std::erase(functions, nullptr);
}

void World::Tick(float deltaTime)
{
	Tick(deltaTime, TickGroup::PrePhysics);
	Tick(deltaTime, TickGroup::PostPhysics);
}

void World::RegisterTickFunction(TickFunction& tickFunction)
{
	if (!tickFunction.canEverTick || tickFunction.isRegistered) { return; }

	tickFunctionsByGroup[static_cast<std::size_t>(tickFunction.tickGroup)].push_back(&tickFunction);
	tickFunction.isRegistered = true;
}

void World::UnregisterTickFunction(TickFunction& tickFunction)
{
	if (!tickFunction.isRegistered) { return; }

	std::vector<TickFunction*>& functions = tickFunctionsByGroup[static_cast<std::size_t>(tickFunction.tickGroup)];
	const auto found = std::ranges::find(functions, &tickFunction);
	assert(found != functions.end() && "등록 중에 tickGroup이 바뀌었다.");
	if (found != functions.end())
	{
		// 도는 중이면 번호가 밀리지 않게 자리만 비운다. 비운 자리는 그 단계의 Tick이 끝날 때 지운다.
		if (isTicking) { *found = nullptr; }
		else { functions.erase(found); }
	}
	tickFunction.isRegistered = false;
}
