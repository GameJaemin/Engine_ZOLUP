#include "GizmoDrawing.h"

#include "Camera/CameraViewInfo.h"
#include "Core/Math/Vector3.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace
{
	// 원 한 바퀴를 나누는 선분 수다. 호는 각도 비율만큼 쓴다.
	constexpr int CircleSegmentCount = 32;

	// 투영 행렬까지 곱한 좌표다. x, y를 w로 나누면 화면에서의 위치(-1부터 1)가 된다.
	struct ClipPoint
	{
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		float w = 0.0f;
	};

	ClipPoint ToClipPoint(const Matrix4x4& viewProjection, const Vector3& point)
	{
		// 행 벡터 (x, y, z, 1)과 행렬을 곱한다.
		const auto& m = viewProjection.m;
		return ClipPoint{
			point.x * m[0][0] + point.y * m[1][0] + point.z * m[2][0] + m[3][0],
			point.x * m[0][1] + point.y * m[1][1] + point.z * m[2][1] + m[3][1],
			point.x * m[0][2] + point.y * m[1][2] + point.z * m[2][2] + m[3][2],
			point.x * m[0][3] + point.y * m[1][3] + point.z * m[2][3] + m[3][3],
		};
	}

	ImVec2 ToScreenPoint(const GizmoView& view, const ClipPoint& point)
	{
		const float ndcX = point.x / point.w;
		const float ndcY = point.y / point.w;
		return ImVec2{ view.imageMin.x + (ndcX + 1.0f) * 0.5f * view.imageSize.x, view.imageMin.y + (1.0f - ndcY) * 0.5f * view.imageSize.y };
	}
}

bool MakeGizmoView(const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax, ImU32 color, float thickness, GizmoView& outView)
{
	const ImVec2 imageSize{ imageMax.x - imageMin.x, imageMax.y - imageMin.y };
	if (imageSize.x <= 0.0f || imageSize.y <= 0.0f) { return false; }

	Matrix4x4 projection;
	if (!cameraViewInfo.CalculateProjectionMatrix(imageSize.x / imageSize.y, projection)) { return false; }

	outView = GizmoView{ cameraViewInfo.CalculateViewMatrix() * projection, imageMin, imageSize, ImGui::GetWindowDrawList(), color, thickness, ImGui::GetStyle().FontScaleDpi };
	return true;
}

void DrawWorldLine(const GizmoView& view, const Vector3& start, const Vector3& end)
{
	ClipPoint a = ToClipPoint(view.viewProjection, start);
	ClipPoint b = ToClipPoint(view.viewProjection, end);

	// z가 0보다 작으면 near 평면보다 카메라 쪽이다. 둘 다 그러면 보이는 부분이 없다.
	if (a.z < 0.0f && b.z < 0.0f) { return; }
	if (a.z < 0.0f || b.z < 0.0f)
	{
		// a에서 b로 가는 길에서 z가 0이 되는 지점의 비율이다. 두 z의 부호가 달라 분모는 0이 아니다.
		const float t = a.z / (a.z - b.z);
		const ClipPoint cut{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, 0.0f, a.w + (b.w - a.w) * t };
		(a.z < 0.0f ? a : b) = cut;
	}

	if (!(a.w > 0.0f) || !(b.w > 0.0f)) { return; }
	view.drawList->AddLine(ToScreenPoint(view, a), ToScreenPoint(view, b), view.color, view.thickness * view.pixelScale);
}

void DrawWorldArc(const GizmoView& view, const Vector3& center, const Vector3& axisA, const Vector3& axisB, float radius, float startAngle, float endAngle)
{
	// 한 바퀴를 CircleSegmentCount개로 나눈 간격에 맞춰 호의 선분 수를 정한다. 최소 한 개다.
	const float fullTurn = 2.0f * std::numbers::pi_v<float>;
	const int segmentCount = (std::max)(1, static_cast<int>(std::ceil(std::abs(endAngle - startAngle) / fullTurn * static_cast<float>(CircleSegmentCount))));

	Vector3 previous = center + (axisA * std::cos(startAngle) + axisB * std::sin(startAngle)) * radius;
	for (int index = 1; index <= segmentCount; ++index)
	{
		const float angle = startAngle + (endAngle - startAngle) * static_cast<float>(index) / static_cast<float>(segmentCount);
		const Vector3 current = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
		DrawWorldLine(view, previous, current);
		previous = current;
	}
}

void DrawWorldCircle(const GizmoView& view, const Vector3& center, const Vector3& axisA, const Vector3& axisB, float radius)
{
	DrawWorldArc(view, center, axisA, axisB, radius, 0.0f, 2.0f * std::numbers::pi_v<float>);
}

void DrawWorldBox(const GizmoView& view, const Matrix4x4& boxToWorld, const Vector3& halfExtents)
{
	// 꼭짓점 번호의 비트 0, 1, 2가 각각 X, Y, Z의 +쪽이다.
	std::array<Vector3, 8> corners;
	for (int index = 0; index < 8; ++index)
	{
		const Vector3 local{
			(index & 1) ? halfExtents.x : -halfExtents.x,
			(index & 2) ? halfExtents.y : -halfExtents.y,
			(index & 4) ? halfExtents.z : -halfExtents.z
		};
		corners[index] = boxToWorld.TransformPoint(local);
	}

	// 번호가 비트 하나만 다른 두 꼭짓점이 한 모서리다.
	for (int index = 0; index < 8; ++index)
	{
		for (const int bit : { 1, 2, 4 })
		{
			if ((index & bit) == 0) { DrawWorldLine(view, corners[index], corners[index | bit]); }
		}
	}
}
