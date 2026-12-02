#include "SkyLightComponent.h"

#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <cmath>
#include <utility>

SkyLightComponent::~SkyLightComponent()
{
	if (registeredRenderScene != nullptr)
	{
		registeredRenderScene->RemoveSkyLightComponent(this);
	}
}

void SkyLightComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	RenderScene& scene = owner->GetWorld().GetRenderScene();
	scene.AddSkyLightComponent(this);
	registeredRenderScene = &scene;
}

void SkyLightComponent::SetCubemap(std::shared_ptr<const TextureCube> newCubemap)
{
	cubemap = std::move(newCubemap);
}

bool SkyLightComponent::SetIntensity(float newIntensity)
{
	if (!std::isfinite(newIntensity) || newIntensity < 0.0f) { return false; }

	intensity = newIntensity;
	return true;
}

void SkyLightComponent::SetEnabled(bool enabled)
{
	isEnabled = enabled;
}
