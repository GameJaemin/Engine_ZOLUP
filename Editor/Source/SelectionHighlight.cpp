#include "SelectionHighlight.h"

#include "Component/StaticMeshComponent.h"
#include "Core/Math/Vector3.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Renderer/DebugDrawList.h"

#include <memory>

namespace
{
	// 선형 RGB다. 직접 선택한 오브젝트와 함께 움직이고 지워지는 자손을 구분한다.
	const Vector3 SelectedColor{ 1.0f, 0.5f, 0.05f };
	const Vector3 DescendantColor{ 0.2f, 0.55f, 1.0f };

	void AppendMeshWireframes(const GameObject& gameObject, const Vector3& color, DebugDrawList& debugDraws)
	{
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			if (const StaticMeshComponent* mesh = dynamic_cast<const StaticMeshComponent*>(component.get()))
			{
				debugDraws.meshWireframes.push_back({ mesh, color });
			}
		}
	}

	void AppendDescendantWireframes(const GameObject& gameObject, DebugDrawList& debugDraws)
	{
		for (const GameObject* child : gameObject.GetChildren())
		{
			AppendMeshWireframes(*child, DescendantColor, debugDraws);
			AppendDescendantWireframes(*child, debugDraws);
		}
	}
}

void AppendSelectionHighlight(const EditorSelection& selection, DebugDrawList& debugDraws)
{
	const GameObject* selected = selection.GetSelectedGameObject();
	if (selected == nullptr) { return; }

	AppendMeshWireframes(*selected, SelectedColor, debugDraws);
	AppendDescendantWireframes(*selected, debugDraws);
}
