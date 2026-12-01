#include "GameApplication.h"

#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "Engine.h"
#include "GameObject.h"
#include "Input/InputDispatcher.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Scene/LevelLoader.h"
#include "Paths.h"
#include "Renderer/RenderScene.h"
#include "ThirdPerson/ThirdPersonCharacter.h"
#include "World.h"
#include "WorldContext.h"

#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	const CameraComponent* FindMapCamera(const std::vector<GameObject*>& levelObjects, std::string_view name)
	{
		const CameraComponent* selectedCamera = nullptr;
		for (const GameObject* object : levelObjects)
		{
			if (object->GetName() != name) { continue; }

			for (const std::unique_ptr<Component>& component : object->GetComponents())
			{
				const CameraComponent* camera = dynamic_cast<const CameraComponent*>(component.get());
				if (camera == nullptr) { continue; }
				if (selectedCamera != nullptr)
				{
					Log::Write(LogLevel::Error, "Camera", std::format("Multiple map cameras match {}", name));
					return nullptr;
				}
				selectedCamera = camera;
			}
		}

		if (selectedCamera == nullptr)
		{
			Log::Write(LogLevel::Error, "Camera", std::format("Map camera {} was not found", name));
		}

		return selectedCamera;
	}
}

GameApplication::GameApplication() = default;

GameApplication::~GameApplication() = default;

bool GameApplication::OnInitialize(Engine& inEngine)
{
	engine = &inEngine;

	gameContext = &engine->CreateWorldContext();
	gameContext->SetWorld(std::make_unique<World>());
	World& world = *gameContext->GetWorld();
	constexpr std::string_view startupLevelPath = "Game/Content/Maps/BistroMap.json";
	constexpr std::string_view spawnCameraName = "BistroCamera";
	std::filesystem::path levelPath;
	if (!Paths::GetAbsolutePath(startupLevelPath, levelPath))
	{
		Log::Write(LogLevel::Error, "Level", std::format("Could not resolve {} from the repository root", startupLevelPath));
		return false;
	}

	const std::optional<std::vector<GameObject*>> loadedObjects = LoadLevel(levelPath, world);
	if (!loadedObjects.has_value()) { return false; }

	// 맵의 빈 객체는 화면에 보이지 않으므로 복원된 값을 콘솔에서 확인한다.
	Log::Write(LogLevel::Info, "Level", std::format("Loaded {} objects", loadedObjects->size()));
	for (const GameObject* object : *loadedObjects)
	{
		const Transform transform = object->GetComponent<TransformComponent>()->GetTransform();
		const Vector3& position = transform.position;
		const Quaternion& rotation = transform.rotation;
		const Vector3& scale = transform.scale;
		Log::Write(LogLevel::Info, "Level", std::format("{}: position(cm) [{}, {}, {}], rotation [{}, {}, {}, {}], scale [{}, {}, {}]", object->GetName(), position.x, position.y, position.z, rotation.x, rotation.y, rotation.z, rotation.w, scale.x, scale.y, scale.z));
	}
	const CameraComponent* spawnCamera = FindMapCamera(*loadedObjects, spawnCameraName);
	if (spawnCamera == nullptr) { return false; }

	const GameObject* mapCameraOwner = spawnCamera->GetGameObject();
	const Transform spawnTransform = mapCameraOwner->GetComponent<TransformComponent>()->GetWorldTransform();
	const Vector3 spawnPosition = spawnTransform.position;
	thirdPerson = std::make_unique<ThirdPersonCharacter>();
	const float spawnYaw = spawnTransform.rotation.ToEulerAngles().yaw;
	if (!thirdPerson->Attach(world, *loadedObjects, spawnPosition, spawnYaw))
	{
		Log::Write(LogLevel::Error, "ThirdPerson", "Could not create the third-person character");
		return false;
	}

	cursorCaptured = true;
	engine->SetCursorConfined(true);
	engine->SetCursorVisible(false);
	Log::Write(LogLevel::Info, "Camera", "Active camera: third-person orbit");
	return true;
}

void GameApplication::OnUpdate(const InputState& input, float deltaTime)
{
	bool justCaptured = false;
	for (const KeyEvent& event : input.GetFrameEvents())
	{
		if (event.type != KeyEventType::Pressed) { continue; }
		if (event.key == Key::Escape && cursorCaptured)
		{
			cursorCaptured = false;
			engine->SetCursorConfined(false);
			engine->SetCursorVisible(true);
		}
		else if (event.key == Key::MouseLeft && !cursorCaptured)
		{
			cursorCaptured = true;
			justCaptured = true;
			engine->SetCursorConfined(true);
			engine->SetCursorVisible(false);
		}
	}
	World& world = *gameContext->GetWorld();
	// 월드의 자동 Tick 뒤에 이동 -> 포즈 -> 카메라를 한 번 적용한다.
	world.GetInputDispatcher().Dispatch(input, deltaTime);
	world.Tick(deltaTime);
	if (thirdPerson)
	{
		thirdPerson->Update(input, deltaTime, cursorCaptured && !justCaptured);
	}
	world.DestroyPendingGameObjects();
	if (!world.GetPhysicsScene().Update(deltaTime))
	{
		Log::Write(LogLevel::Warning, "Physics", "Failed to update game physics");
	}
}

std::optional<SceneRenderRequest> GameApplication::GetRenderRequest()
{
	World& world = *gameContext->GetWorld();
	const CameraComponent* camera = world.GetActiveCamera();
	if (camera == nullptr) { return std::nullopt; }

	CameraViewInfo cameraViewInfo;
	if (!camera->GetCameraViewInfo(cameraViewInfo)) { return std::nullopt; }

	SceneRenderRequest request{ world.GetRenderScene(), cameraViewInfo, nullptr, camera->GetSaturation() };
	request.postProcessPasses = camera->MakePostProcessPasses();
	return request;
}

void GameApplication::OnShutdown() noexcept
{
	thirdPerson.reset();
	if (gameContext != nullptr)
	{
		// World 파괴와 종료 정리는 Engine이 한다. 삭제 예정 객체의 알림만 먼저 보낸다.
		gameContext->GetWorld()->DestroyPendingGameObjects();
	}
	gameContext = nullptr;

	if (engine != nullptr)
	{
		engine->SetCursorVisible(true);
		engine->SetCursorConfined(false);
	}

	engine = nullptr;
}
