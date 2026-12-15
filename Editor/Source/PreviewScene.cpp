#include "PreviewScene.h"

#include "AssetManager.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/SkyboxComponent.h"
#include "Component/SkyLightComponent.h"
#include "Core/Log.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Transform.h"
#include "Engine.h"
#include "GameObject.h"
#include "SubViewport.h"
#include "Texture/TextureCube.h"
#include "World.h"
#include "WorldContext.h"

#include <utility>

namespace
{
	// 엔진 기본 하늘이다. Skybox와 SkyLight가 함께 쓴다.
	constexpr const char* DefaultSkyPath = "Engine/Content/Textures/kloofendal_48d_partly_cloudy_puresky_4k.hdr";
}

void PreviewScene::Initialize(Engine& engine, std::unique_ptr<SubViewport> newViewport)
{
	context = &engine.CreateWorldContext();
	// 미리보기는 플레이하지 않으므로 갱신하지 않고 BeginPlay도 부르지 않는다.
	context->SetRunning(false);
	context->SetWorld(std::make_unique<World>(WorldType::Inactive));
	newViewport->SetWorldContext(context);
	viewport = newViewport.get();
	engine.AddViewport(std::move(newViewport));
}

void PreviewScene::Shutdown()
{
	if (viewport != nullptr && !viewport->ShutdownRenderTarget())
	{
		Log::Write(LogLevel::Error, "Editor", "Failed to request preview render target release");
	}
}

World* PreviewScene::GetWorld() const
{
	return context != nullptr ? context->GetWorld() : nullptr;
}

void PreviewScene::AddDefaultEnvironment()
{
	World* world = GetWorld();
	if (hasDefaultEnvironment || world == nullptr) { return; }
	hasDefaultEnvironment = true;

	// 앞 위쪽에서 비스듬히 비춘다. 각도는 도 단위다.
	Transform lightTransform;
	lightTransform.rotation = Quaternion::CreateFromEulerAngles(EulerAngles{ 50.0f, -30.0f, 0.0f });
	GameObject* light = world->CreateGameObject("Preview Light", lightTransform);
	if (light != nullptr) { light->AddComponent(std::make_unique<DirectionalLightComponent>()); }

	GameObject* sky = world->CreateGameObject("Preview Sky", Transform{});
	if (sky == nullptr) { return; }
	// 값은 붙이기 전에 채운다(GameObject::AddComponent 계약). 읽지 못한 이유는 LoadTextureCube가 로그로 남긴다.
	std::shared_ptr<const TextureCube> cubemap = AssetManager::Get().LoadTextureCube(DefaultSkyPath);
	std::unique_ptr<SkyLightComponent> skyLight = std::make_unique<SkyLightComponent>();
	if (cubemap != nullptr)
	{
		std::unique_ptr<SkyboxComponent> skybox = std::make_unique<SkyboxComponent>();
		skybox->SetCubemap(cubemap);
		defaultSkybox = skybox.get();
		sky->AddComponent(std::move(skybox));
		skyLight->SetCubemap(std::move(cubemap));
	}
	else
	{
		// 기본 color(흰색)가 모든 방향에서 들어온다.
		Log::Write(LogLevel::Warning, "Editor", "Preview sky is not available, using a uniform sky light");
		skyLight->SetSourceType(SkyLightSourceType::Color);
	}
	sky->AddComponent(std::move(skyLight));
}

void PreviewScene::SetSkyVisible(bool visible)
{
	if (SkyboxComponent* skybox = defaultSkybox.Get()) { skybox->SetEnabled(visible); }
}

bool PreviewScene::IsSkyVisible() const
{
	const SkyboxComponent* skybox = defaultSkybox.Get();
	return skybox != nullptr && skybox->IsEnabled();
}
