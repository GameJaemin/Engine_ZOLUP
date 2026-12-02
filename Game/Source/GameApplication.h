#pragma once

#include "IApplication.h"
#include "Renderer/SceneRenderRequest.h"

#include <memory>
#include <optional>

class Engine;
class ThirdPersonCharacter;
class WorldContext;

class GameApplication final : public IApplication
{
public:
	GameApplication();
	~GameApplication() override;

	bool OnInitialize(Engine& inEngine) override;
	void OnUpdate(const InputState& input, float deltaTime) override;
	std::optional<SceneRenderRequest> GetRenderRequest() override;
	void OnShutdown() noexcept override;

private:
	// OnInitialize에서 빌리고 OnShutdown에서 비운다. 소유하지 않는다.
	Engine* engine = nullptr;

	// OnInitialize에서 Engine에 만들어 달라고 해 빌리고 OnShutdown에서 비운다. Engine이 소유하며 종료 때 정리한다.
	WorldContext* gameContext = nullptr;
	// World보다 먼저 해제해 생성 객체와 카메라 연결을 정리한다.
	std::unique_ptr<ThirdPersonCharacter> thirdPerson;
	bool cursorCaptured = false;
};
