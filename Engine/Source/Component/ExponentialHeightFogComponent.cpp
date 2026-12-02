#include "ExponentialHeightFogComponent.h"

#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <cmath>

ExponentialHeightFogComponent::~ExponentialHeightFogComponent()
{
	if (registeredRenderScene != nullptr)
	{
		registeredRenderScene->RemoveExponentialHeightFogComponent(this);
	}
}

void ExponentialHeightFogComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	RenderScene& scene = owner->GetWorld().GetRenderScene();
	scene.AddExponentialHeightFogComponent(this);
	registeredRenderScene = &scene;
}

void ExponentialHeightFogComponent::SetEnabled(bool enabled)
{
	isEnabled = enabled;
}

bool ExponentialHeightFogComponent::SetColor(const Vector3& newColor)
{
	if (!std::isfinite(newColor.x) || !std::isfinite(newColor.y) || !std::isfinite(newColor.z)) { return false; }
	if (newColor.x < 0.0f || newColor.y < 0.0f || newColor.z < 0.0f) { return false; }

	color = newColor;
	return true;
}

bool ExponentialHeightFogComponent::SetDensity(float newDensity)
{
	if (!std::isfinite(newDensity) || newDensity < 0.0f) { return false; }

	density = newDensity;
	return true;
}

bool ExponentialHeightFogComponent::SetHeightFalloff(float newHeightFalloff)
{
	if (!std::isfinite(newHeightFalloff) || newHeightFalloff < 0.0f) { return false; }

	heightFalloff = newHeightFalloff;
	return true;
}

bool ExponentialHeightFogComponent::SetBaseHeight(float newBaseHeight)
{
	if (!std::isfinite(newBaseHeight)) { return false; }

	baseHeight = newBaseHeight;
	return true;
}

bool ExponentialHeightFogComponent::SetStartDistance(float newStartDistance)
{
	if (!std::isfinite(newStartDistance) || newStartDistance < 0.0f) { return false; }

	startDistance = newStartDistance;
	return true;
}

bool ExponentialHeightFogComponent::SetCutoffDistance(float newCutoffDistance)
{
	if (!std::isfinite(newCutoffDistance) || newCutoffDistance < 0.0f) { return false; }

	cutoffDistance = newCutoffDistance;
	return true;
}

bool ExponentialHeightFogComponent::SetMaxOpacity(float newMaxOpacity)
{
	// 범위 비교는 NaN에서 거짓이 되므로 유한 검사를 겸한다.
	if (!(newMaxOpacity >= 0.0f && newMaxOpacity <= 1.0f)) { return false; }

	maxOpacity = newMaxOpacity;
	return true;
}
