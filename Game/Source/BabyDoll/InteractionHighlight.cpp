#include "InteractionHighlight.h"

#include "Component/StaticMeshComponent.h"
#include "GameObject.h"
#include "Renderer/DebugDrawList.h"
#include "Renderer/Material.h"
#include "World.h"

#include <memory>

namespace
{
	/** gameObject와 모든 자손의 메시를 color 외곽선으로 debugDraws에 넣고 넣은 수를 반환한다. */
	std::size_t AppendMeshOutlines(const GameObject& gameObject, const Vector3& color, DebugDrawList& debugDraws)
	{
		std::size_t count = 0;
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			if (const StaticMeshComponent* mesh = dynamic_cast<const StaticMeshComponent*>(component.get()))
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
				if (invisible) { continue; }
				debugDraws.meshOutlines.push_back({ mesh, color });
				++count;
			}
		}

		for (const GameObject* child : gameObject.GetChildren())
		{
			count += AppendMeshOutlines(*child, color, debugDraws);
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

std::size_t InteractionHighlight::AppendTo(const World& world, DebugDrawList& debugDraws) const
{
	std::size_t count = 0;
	for (const std::pair<const std::string, InteractionHighlightTarget>& entry : targets)
	{
		const InteractionHighlightTarget& target = entry.second;
		const GameObject* root = world.FindGameObject(target.root);
		if (root == nullptr) { continue; }
		count += AppendMeshOutlines(*root, GetColor(target.style), debugDraws);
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
