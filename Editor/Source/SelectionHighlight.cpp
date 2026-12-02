#include "SelectionHighlight.h"

#include "Component/StaticMeshComponent.h"
#include "Core/Math/Vector3.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Renderer/DebugDrawList.h"

#include <memory>

namespace
{
	// 선형 RGB다. 선택한 오브젝트와 함께 움직이고 지워지는 자손에도 같은 색을 쓴다.
	const Vector3 SelectedColor{ 1.0f, 0.5f, 0.05f };

	/** gameObject와 모든 자손의 메시를 선택 색 외곽선으로 추가한다. */
	void AppendMeshOutlines(const GameObject& gameObject, DebugDrawList& debugDraws)
	{
		for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
		{
			if (const StaticMeshComponent* mesh = dynamic_cast<const StaticMeshComponent*>(component.get()))
			{
				debugDraws.meshOutlines.push_back({ mesh, SelectedColor });
			}
		}

		for (const GameObject* child : gameObject.GetChildren())
		{
			AppendMeshOutlines(*child, debugDraws);
		}
	}
}

void AppendSelectionHighlight(const EditorSelection& selection, DebugDrawList& debugDraws)
{
	const GameObject* selected = selection.GetSelectedGameObject();
	if (selected == nullptr) { return; }

	AppendMeshOutlines(*selected, debugDraws);
}
