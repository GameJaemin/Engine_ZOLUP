#include "SplineVisualizer.h"

#include "Component/SplineComponent.h"
#include "ComponentVisualizer.h"
#include "Core/Math/Vector3.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <cstddef>
#include <vector>

namespace
{
	constexpr const char* ShowName = "Spline";
	// 선택하지 않은 경로는 흐리게 그려 다른 표시를 덜 가린다.
	constexpr ImU32 LineColor = IM_COL32(255, 170, 60, 140);
	constexpr ImU32 SelectedLineColor = IM_COL32(255, 200, 80, 255);
	constexpr float LineThickness = 1.5f;
	constexpr float SelectedLineThickness = 2.5f;

	/** 점 객체를 옮기는 동안에도 보이도록 경로 객체의 선택과 상관없이 그린다. */
	void DrawSplineLines(const Component& component, GizmoView view, VisualizerSelection selection)
	{
		const bool selected = selection == VisualizerSelection::Selected;
		view.color = selected ? SelectedLineColor : LineColor;
		view.thickness = selected ? SelectedLineThickness : LineThickness;

		const std::vector<Vector3> curve = static_cast<const SplineComponent&>(component).GetCurvePositions();
		for (std::size_t index = 1; index < curve.size(); ++index) { DrawWorldLine(view, curve[index - 1], curve[index]); }
	}
}

bool RegisterSplineVisualizer(ComponentVisualizerRegistry& registry)
{
	return registry.Register<SplineComponent>({ .showName = ShowName, .showCategory = "Components", .drawLines = DrawSplineLines });
}
