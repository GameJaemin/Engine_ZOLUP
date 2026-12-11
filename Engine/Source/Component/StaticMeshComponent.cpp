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

void StaticMeshComponent::ResetFurSimulation()
{
	if (registeredRenderScene != nullptr) { registeredRenderScene->ResetFurSimulation(this); }
}

void StaticMeshComponent::SetStaticMesh(std::shared_ptr<const StaticMesh> newStaticMesh)
{
	staticMesh = std::move(newStaticMesh);
}

namespace
{
	// 사용할 재질이 없을 때 돌려줄 빈 포인터다. 반환형이 참조라서 수명이 끝나지 않는 객체를 쓴다.
	const std::shared_ptr<const Material> NoMaterial;

	/** 덮어쓸 재질로 쓸 수 있으면 true다. nullptr는 덮어쓰지 않음이라 true다. */
	bool IsValidOverrideMaterial(const std::shared_ptr<const Material>& material)
	{
		if (material == nullptr) { return true; }

		const auto isInUnitRange = [](float value)
		{
			return std::isfinite(value) && value >= 0.0f && value <= 1.0f;
		};

		const MaterialParameters& parameters = material->parameters;
		const Vector3& color = parameters.baseColor;
		return isInUnitRange(color.x) && isInUnitRange(color.y) && isInUnitRange(color.z) && isInUnitRange(parameters.roughness) && isInUnitRange(parameters.metallic);
	}
}

bool StaticMeshComponent::SetMaterial(std::size_t slotIndex, std::shared_ptr<const Material> newMaterial)
{
	const bool isValid = IsValidOverrideMaterial(newMaterial);
	if (!isValid) { newMaterial.reset(); }

	if (slotIndex >= materials.size())
	{
		// 덮어쓰지 않는 값을 목록 밖에 넣을 때는 늘리지 않는다.
		if (newMaterial == nullptr) { return isValid; }
		materials.resize(slotIndex + 1);
	}

	materials[slotIndex] = std::move(newMaterial);
	TrimMaterials();
	return isValid;
}

const std::shared_ptr<const Material>& StaticMeshComponent::GetMaterial(std::size_t slotIndex) const
{
	return slotIndex < materials.size() ? materials[slotIndex] : NoMaterial;
}

bool StaticMeshComponent::SetMaterials(std::vector<std::shared_ptr<const Material>> newMaterials)
{
	bool isValid = true;
	for (std::shared_ptr<const Material>& material : newMaterials)
	{
		if (IsValidOverrideMaterial(material)) { continue; }

		material.reset();
		isValid = false;
	}

	materials = std::move(newMaterials);
	TrimMaterials();
	return isValid;
}

const std::shared_ptr<const Material>& StaticMeshComponent::GetActiveMaterial(std::size_t slotIndex) const
{
	const std::shared_ptr<const Material>& overrideMaterial = GetMaterial(slotIndex);
	if (IsAssetUsable(overrideMaterial)) { return overrideMaterial; }
	if (!IsAssetUsable(staticMesh) || slotIndex >= staticMesh->materials.size()) { return NoMaterial; }
	return staticMesh->materials[slotIndex];
}

std::size_t StaticMeshComponent::GetMaterialSlotCount() const
{
	return IsAssetUsable(staticMesh) ? staticMesh->GetMaterialSlotCount() : 0;
}

void StaticMeshComponent::TrimMaterials()
{
	while (!materials.empty() && materials.back() == nullptr) { materials.pop_back(); }
}
