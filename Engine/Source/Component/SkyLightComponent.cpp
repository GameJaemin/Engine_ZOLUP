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

void SkyLightComponent::SetSourceType(SkyLightSourceType newSourceType)
{
	sourceType = newSourceType;
}

void SkyLightComponent::SetCubemap(std::shared_ptr<const TextureCube> newCubemap)
{
	cubemap = std::move(newCubemap);
}

bool SkyLightComponent::SetColor(const Vector3& newColor)
{
	if (!std::isfinite(newColor.x) || !std::isfinite(newColor.y) || !std::isfinite(newColor.z)) { return false; }
	if (newColor.x < 0.0f || newColor.y < 0.0f || newColor.z < 0.0f) { return false; }

	color = newColor;
	return true;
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
