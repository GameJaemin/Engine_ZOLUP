#include "StaticMeshComponent.h"

#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "Renderer/Material.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <cmath>
#include <utility>

StaticMeshComponent::~StaticMeshComponent()
{
	if (registeredRenderScene != nullptr)
	{
		registeredRenderScene->RemoveStaticMeshComponent(this);
	}
}

void StaticMeshComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	RenderScene& renderScene = owner->GetWorld().GetRenderScene();
	renderScene.AddStaticMeshComponent(this);
	registeredRenderScene = &renderScene;
}

void StaticMeshComponent::SetStaticMesh(std::shared_ptr<const StaticMesh> newStaticMesh)
{
	staticMesh = std::move(newStaticMesh);
}

bool StaticMeshComponent::SetMaterial(std::shared_ptr<const Material> newMaterial)
{
	if (newMaterial != nullptr)
	{
		const auto isInUnitRange = [](float value)
		{
			return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
		};

		const MaterialParameters& parameters = newMaterial->parameters;
		const Vector3& color = parameters.baseColor;
		if (!isInUnitRange(color.x) || !isInUnitRange(color.y) || !isInUnitRange(color.z) || !isInUnitRange(parameters.roughness) || !isInUnitRange(parameters.metallic))
		{
			material.reset();
			return false;
		}
	}

	material = std::move(newMaterial);
	return true;
}

const std::shared_ptr<const Material>& StaticMeshComponent::GetActiveMaterial() const
{
	// 사용할 재질이 없을 때 돌려줄 빈 포인터다. 반환형이 참조라서 수명이 끝나지 않는 객체를 쓴다.
	static const std::shared_ptr<const Material> noMaterial;
	if (IsAssetUsable(material)) { return material; }
	if (!IsAssetUsable(staticMesh)) { return noMaterial; }
	return staticMesh->material;
}
