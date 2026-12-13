#pragma once

#include "Core/Math/Matrix4x4.h"

#include <imgui.h>

struct CameraViewInfo;
struct Vector3;

/** 뷰포트 이미지 위에 월드 선을 한 번 그리는 동안 함께 쓰는 값이다. */
struct GizmoView
{
	Matrix4x4 viewProjection;
	// 장면 이미지의 왼쪽 위 모서리와 크기다. ImGui 화면 좌표다.
	ImVec2 imageMin;
	ImVec2 imageSize;
	// 비소유이며 이번 프레임의 ImGui가 소유한다.
	ImDrawList* drawList = nullptr;
	ImU32 color = 0;
	// 선 굵기이며 단위는 배율 100% 기준 픽셀이다. 그릴 때 pixelScale을 곱하므로 시각화 코드는 곱하지 않는다.
	float thickness = 1.0f;
	// 모니터 DPI 배율(ImGui::GetStyle().FontScaleDpi)이다. MakeGizmoView가 채운다. 화면에 직접 그리는 픽셀 값(글자 상자 여백 등)도 이 값을 곱한다.
	float pixelScale = 1.0f;
};

/** 장면 이미지 크기로 투영을 계산해 outView를 채운다. 이미지가 비었거나 투영에 실패하면 false. ImGui 창을 그리는 중에 호출한다. */
bool MakeGizmoView(const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax, ImU32 color, float thickness, GizmoView& outView);

/** 월드 좌표(cm)의 선분을 그린다. near 평면 뒤로 넘어가는 부분은 잘라 낸다. */
void DrawWorldLine(const GizmoView& view, const Vector3& start, const Vector3& end);

/**
 * 월드 좌표의 호를 선분으로 그린다. axisA와 axisB는 호가 놓인 평면의 서로 수직인 단위 벡터다.
 * 각도는 라디안이며 axisA 쪽이 0, axisB 쪽이 Pi/2다. radius의 단위는 cm다.
 */
void DrawWorldArc(const GizmoView& view, const Vector3& center, const Vector3& axisA, const Vector3& axisB, float radius, float startAngle, float endAngle);

/** 월드 좌표의 원을 선분으로 그린다. 인자는 DrawWorldArc와 같다. */
void DrawWorldCircle(const GizmoView& view, const Vector3& center, const Vector3& axisA, const Vector3& axisB, float radius);

/** boxToWorld로 옮긴, 원점 중심 반크기 halfExtents(cm)인 상자의 모서리 12개를 그린다. */
void DrawWorldBox(const GizmoView& view, const Matrix4x4& boxToWorld, const Vector3& halfExtents);
