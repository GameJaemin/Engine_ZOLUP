#include "CameraVisualizer.h"

#include "Camera/CameraViewInfo.h"
#include "Component/CameraComponent.h"
#include "ComponentVisualizer.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector3.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
	constexpr const char* ShowName = "Camera";
	constexpr ImU32 LineColor = IM_COL32(220, 220, 220, 255);
	constexpr float LineThickness = 1.5f;
	// 카메라는 화면 비율을 갖지 않는다(그릴 영역이 정한다). 엔진 UI 기준 크기 1920x1080과 같은 16:9로 그린다.
	constexpr float DisplayAspectRatio = 16.0f / 9.0f;
	// near부터 이 거리(cm)까지만 그린다. far가 더 가까우면 far까지 그린다.
	constexpr float MaxDisplayDepth = 1000.0f;

	void DrawCameraIcon(ImDrawList& drawList, const ImVec2& center, ImU32 color, float scale)
	{
		const float x = center.x;
		const float y = center.y;
		const float s = scale;
		drawList.AddRectFilled(ImVec2{ x - 7.0f * s, y - 4.0f * s }, ImVec2{ x + 2.0f * s, y + 4.0f * s }, color, 1.0f * s);
		drawList.AddQuadFilled(ImVec2{ x + 2.0f * s, y - 2.0f * s }, ImVec2{ x + 7.0f * s, y - 4.0f * s }, ImVec2{ x + 7.0f * s, y + 4.0f * s }, ImVec2{ x + 2.0f * s, y + 2.0f * s }, color);
	}

	/** 카메라 앞 depth(cm) 위치에 놓인 시야 사각형의 반폭과 반높이(cm)다. 직교 모드는 depth와 상관없다. */
	void GetHalfExtents(const CameraViewInfo& info, float depth, float& outHalfWidth, float& outHalfHeight)
	{
		if (info.projectionMode == CameraProjectionMode::Perspective)
		{
			outHalfHeight = depth * std::tan(Math::DegreesToRadians(info.verticalFovDegrees) * 0.5f);
		}
		else
		{
			outHalfHeight = info.orthographicHeight * 0.5f;
		}
		outHalfWidth = outHalfHeight * DisplayAspectRatio;
	}

	/** 카메라 공간(x 오른쪽, y 위, z 앞)에서 depth 위치의 시야 사각형 꼭짓점 4개를 월드 좌표로 채운다. 순서는 사각형을 한 바퀴 도는 순서다. */
	void MakeWorldCorners(const CameraViewInfo& info, const Matrix4x4& cameraToWorld, float depth, Vector3 (&outCorners)[4])
	{
		float halfWidth = 0.0f;
		float halfHeight = 0.0f;
		GetHalfExtents(info, depth, halfWidth, halfHeight);
		outCorners[0] = cameraToWorld.TransformPoint(Vector3{ -halfWidth, halfHeight, depth });
		outCorners[1] = cameraToWorld.TransformPoint(Vector3{ halfWidth, halfHeight, depth });
		outCorners[2] = cameraToWorld.TransformPoint(Vector3{ halfWidth, -halfHeight, depth });
		outCorners[3] = cameraToWorld.TransformPoint(Vector3{ -halfWidth, -halfHeight, depth });
	}

	/** near 사각형, 표시 거리의 사각형, 두 사각형의 꼭짓점을 잇는 선 4개를 그린다. */
	void DrawCameraFrustum(const GizmoView& view, const CameraComponent& camera)
	{
		CameraViewInfo info;
		if (!camera.GetCameraViewInfo(info)) { return; }

		const float nearDepth = info.nearClipDistance;
		const float farDepth = std::min(info.farClipDistance, nearDepth + MaxDisplayDepth);
		// CalculateViewMatrix(이동 * 회전의 역)의 반대 방향이다.
		const Matrix4x4 cameraToWorld = Matrix4x4::CreateFromQuaternion(info.rotation) * Matrix4x4::CreateTranslation(info.position);

		Vector3 nearCorners[4];
		Vector3 farCorners[4];
		MakeWorldCorners(info, cameraToWorld, nearDepth, nearCorners);
		MakeWorldCorners(info, cameraToWorld, farDepth, farCorners);

		for (int index = 0; index < 4; ++index)
		{
			const int next = (index + 1) % 4;
			DrawWorldLine(view, nearCorners[index], nearCorners[next]);
			DrawWorldLine(view, farCorners[index], farCorners[next]);
			DrawWorldLine(view, nearCorners[index], farCorners[index]);
		}
	}
}

bool RegisterCameraVisualizer(ComponentVisualizerRegistry& registry)
{
	ComponentVisualizer camera{ .showName = ShowName, .showCategory = "Components", .drawIcon = DrawCameraIcon };
	camera.drawLines = [](const Component& component, GizmoView view, VisualizerSelection selection)
	{
		if (selection != VisualizerSelection::Selected) { return; }
		view.color = LineColor;
		view.thickness = LineThickness;
		DrawCameraFrustum(view, static_cast<const CameraComponent&>(component));
	};
	return registry.Register<CameraComponent>(std::move(camera));
}
