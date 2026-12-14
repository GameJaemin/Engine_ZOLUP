#include "EditorGrid.h"

#include "Camera/CameraViewInfo.h"
#include "Core/Math/Vector3.h"
#include "GizmoDrawing.h"

#include <cmath>

namespace
{
	// 칸 한 변의 길이(cm)다.
	constexpr float CellSizeCm = 100.0f;
	// 카메라 바로 아래 격자점에서 한 방향으로 그리는 칸 수다. 50이면 가로세로 100m다.
	constexpr int HalfCellCount = 50;
	// 물체를 덜 가리도록 옅은 회색이다.
	constexpr ImU32 LineColor = IM_COL32(128, 128, 128, 60);
	constexpr float LineThickness = 1.0f;
}

void DrawFloorGrid(const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax)
{
	GizmoView view;
	if (!MakeGizmoView(cameraViewInfo, imageMin, imageMax, LineColor, LineThickness, view)) { return; }

	// 카메라 바로 아래 격자점을 중심으로 삼는다. 카메라가 움직여도 선은 1m 배수 위치에 머문다.
	const float centerX = std::floor(cameraViewInfo.position.x / CellSizeCm) * CellSizeCm;
	const float centerZ = std::floor(cameraViewInfo.position.z / CellSizeCm) * CellSizeCm;
	const float extent = static_cast<float>(HalfCellCount) * CellSizeCm;

	for (int index = -HalfCellCount; index <= HalfCellCount; ++index)
	{
		const float offset = static_cast<float>(index) * CellSizeCm;
		DrawWorldLine(view, { centerX + offset, 0.0f, centerZ - extent }, { centerX + offset, 0.0f, centerZ + extent });
		DrawWorldLine(view, { centerX - extent, 0.0f, centerZ + offset }, { centerX + extent, 0.0f, centerZ + offset });
	}
}
