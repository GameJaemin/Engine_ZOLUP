#include "InteractionHighlight.h"

#include "Component/StaticMeshComponent.h"
#include "GameObject.h"
#include "Renderer/Material.h"
#include "World.h"

#include <memory>
#include <optional>

namespace
{
	/** gameObject와 모든 자손의 메시에 외곽선 색을 넣고 넣은 수를 반환한다. nullopt면 지운다. */
	std::size_t SetMeshOutlines(const GameObject& gameObject, const std::optional<Vector3>& color)
	{
		std::size_t count = 0;
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			if (StaticMeshComponent* mesh = dynamic_cast<StaticMeshComponent*>(component.get()))
			{
				// Invisible click pickers (fully transparent blended meshes, e.g. the duck's
				// selection proxy) would outline a box instead of the art: outline only what is seen.
				const std::size_t slots = mesh->GetMaterialSlotCount();
				bool invisible = slots > 0;
				for (std::size_t slot = 0; slot < slots && invisible; ++slot)
				{
					const std::shared_ptr<const Material>& material = mesh->GetActiveMaterial(slot);
					invisible = material && material->parameters.alphaMode == MaterialAlphaMode::Blend && material->parameters.baseColorAlpha <= 0.001f;
				}
				if (invisible && color) { continue; }
				mesh->SetOutlineColor(color);
				++count;
			}
		}

		for (const GameObject* child : gameObject.GetChildren())
		{
			count += SetMeshOutlines(*child, color);
		}
		return count;
	}
}

void InteractionHighlight::Show(const std::string& owner, const ObjectID& root, InteractionHighlightStyle style)
{
	if (!root.IsValid())
	{
		Hide(owner);
		return;
	}
	targets.insert_or_assign(owner, InteractionHighlightTarget{ root, style });
}

void InteractionHighlight::Hide(const std::string& owner)
{
	targets.erase(owner);
}

void InteractionHighlight::HideAll()
{
	targets.clear();
}

const InteractionHighlightTarget* InteractionHighlight::Find(const std::string& owner) const
{
	const auto found = targets.find(owner);
	return found != targets.end() ? &found->second : nullptr;
}

std::size_t InteractionHighlight::Apply(World& world)
{
	for (const ObjectID& id : paintedRoots)
	{
		if (const GameObject* root = world.FindGameObject(id)) { SetMeshOutlines(*root, std::nullopt); }
	}
	paintedRoots.clear();

	std::size_t count = 0;
	for (const std::pair<const std::string, InteractionHighlightTarget>& entry : targets)
	{
		const InteractionHighlightTarget& target = entry.second;
		const GameObject* root = world.FindGameObject(target.root);
		if (root == nullptr) { continue; }
		count += SetMeshOutlines(*root, GetColor(target.style));
		paintedRoots.push_back(target.root);
	}
	return count;
}

Vector3 InteractionHighlight::GetColor(InteractionHighlightStyle style)
{
	// 안내 UI 색(v5 4.8)에 맞춘다. 활성은 흰색, 비활성은 어두운 회색, 잠김은 그 사이 회색이다.
	switch (style)
	{
	case InteractionHighlightStyle::Preview: return Vector3{ 0.2f, 0.2f, 0.2f };
	case InteractionHighlightStyle::Locked: return Vector3{ 0.45f, 0.45f, 0.45f };
	case InteractionHighlightStyle::Active: break;
	}
	return Vector3{ 1.0f, 1.0f, 1.0f };
}
