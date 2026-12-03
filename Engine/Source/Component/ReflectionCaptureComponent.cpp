#include "ReflectionCaptureComponent.h"

#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <cmath>
#include <utility>

ReflectionCaptureComponent::~ReflectionCaptureComponent()
{
	if (registeredRenderScene != nullptr)
	{
		registeredRenderScene->RemoveReflectionCaptureComponent(this);
	}
}

void ReflectionCaptureComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	RenderScene& scene = owner->GetWorld().GetRenderScene();
	scene.AddReflectionCaptureComponent(this);
	registeredRenderScene = &scene;
}

void ReflectionCaptureComponent::SetCubemap(std::shared_ptr<const TextureCube> newCubemap)
{
	cubemap = std::move(newCubemap);
}

bool ReflectionCaptureComponent::SetIntensity(float newIntensity)
{
	if (!std::isfinite(newIntensity) || newIntensity < 0.0f) { return false; }

	intensity = newIntensity;
	return true;
}

bool ReflectionCaptureComponent::SetBoxHalfExtents(const Vector3& newHalfExtents)
{
	if (!std::isfinite(newHalfExtents.x) || !std::isfinite(newHalfExtents.y) || !std::isfinite(newHalfExtents.z)) { return false; }
	if (newHalfExtents.x <= 0.0f || newHalfExtents.y <= 0.0f || newHalfExtents.z <= 0.0f) { return false; }

	boxHalfExtents = newHalfExtents;
	return true;
}

bool ReflectionCaptureComponent::ContainsWorldPoint(const Vector3& worldPoint) const
{
	const GameObject* owner = GetGameObject();
	if (owner == nullptr) { return false; }

	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (transform == nullptr) { return false; }

	// 월드 좌표를 상자 기준 좌표로 바꾼다. 상자 기준에서는 원점이 중심이고 축에 나란하다.
	Matrix4x4 worldToLocal;
	if (!transform->GetWorldMatrix().GetAffineInverse(worldToLocal)) { return false; }

	const Vector3 localPoint = worldToLocal.TransformPoint(worldPoint);
	return std::abs(localPoint.x) <= boxHalfExtents.x && std::abs(localPoint.y) <= boxHalfExtents.y && std::abs(localPoint.z) <= boxHalfExtents.z;
}

void ReflectionCaptureComponent::SetEnabled(bool enabled)
{
	isEnabled = enabled;
}
