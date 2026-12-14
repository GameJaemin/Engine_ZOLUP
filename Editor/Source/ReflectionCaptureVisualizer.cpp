#include "ReflectionCaptureVisualizer.h"

#include "Component/ReflectionCaptureComponent.h"
#include "Component/TransformComponent.h"
#include "ComponentVisualizer.h"
#include "GameObject.h"
#include "GizmoDrawing.h"

#include <imgui.h>

namespace
{
	// 라이트(연노랑), 콜라이더(초록), 선택 외곽선(주황)과 구분되는 하늘색이다.
	constexpr ImU32 LineColor = IM_COL32(90, 200, 255, 255);
	constexpr float LineThickness = 1.5f;

	/** 반사 구슬 모양: 원 테두리와 왼쪽 위의 작은 하이라이트 */
	void DrawReflectionCaptureIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color, float scale)
	{
		drawList.AddCircle(center, 6.5f * scale, color, 0, 1.5f * scale);
		drawList.AddCircleFilled(ImVec2{ center.x - 2.5f * scale, center.y - 2.5f * scale }, 2.0f * scale, color);
	}

	/** 선택한 객체의 선택 범위 상자를 그린다. 카메라가 이 상자 안에 있을 때 이 캡처가 IBL 후보가 된다(고르는 규칙은 RenderScene). 상자에는 객체의 위치, 회전, 배율이 적용된다. */
	void DrawReflectionCaptureLines(const Component& component, GizmoView view, VisualizerSelection selection)
	{
		if (selection != VisualizerSelection::Selected) { return; }
		const TransformComponent* transform = component.GetGameObject()->GetComponent<TransformComponent>();
		if (transform == nullptr) { return; }

		view.color = LineColor;
		view.thickness = LineThickness;
		const ReflectionCaptureComponent& capture = static_cast<const ReflectionCaptureComponent&>(component);
		DrawWorldBox(view, transform->GetWorldMatrix(), capture.GetBoxHalfExtents());
	}
}

bool RegisterReflectionCaptureVisualizer(ComponentVisualizerRegistry& registry)
{
	return registry.Register<ReflectionCaptureComponent>({
		.showName = "Reflection Capture",
		.showCategory = "Components",
		.drawIcon = DrawReflectionCaptureIcon,
		.drawLines = DrawReflectionCaptureLines,
	});
}
