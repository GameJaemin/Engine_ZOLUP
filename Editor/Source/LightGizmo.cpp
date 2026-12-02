#include "LightGizmo.h"

#include "Camera/CameraViewInfo.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector3.h"
#include "EditorSelection.h"
#include "GameObject.h"

#include <imgui.h>

#include <cmath>
#include <numbers>

namespace
{
	constexpr ImU32 LineColor = IM_COL32(244, 220, 144, 255);
	constexpr float LineThickness = 1.5f;
	// 원 하나를 나누는 선분 수다.
	constexpr int CircleSegmentCount = 32;
	// Directional 화살표의 치수(cm)다. 월드 크기라서 멀어지면 작게 보인다.
	constexpr float ArrowLength = 100.0f;
	constexpr float ArrowHeadLength = 25.0f;
	constexpr float ArrowHeadRadius = 10.0f;

	// 한 번 그리는 동안 함께 쓰는 값이다.
	struct GizmoView
	{
		Matrix4x4 viewProjection;
		// 장면 이미지의 왼쪽 위 모서리와 크기다. ImGui 화면 좌표다.
		ImVec2 imageMin;
		ImVec2 imageSize;
		// 비소유이며 이번 프레임의 ImGui가 소유한다.
		ImDrawList* drawList = nullptr;
	};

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

	/** 월드 좌표의 선분을 그린다. near 평면 뒤로 넘어가는 부분은 잘라 낸다. */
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
		view.drawList->AddLine(ToScreenPoint(view, a), ToScreenPoint(view, b), LineColor, LineThickness);
	}

	/**
	 * 월드 좌표의 원을 선분으로 그린다. axisA와 axisB는 원이 놓인 평면의 서로 수직인 단위 벡터다.
	 * radius의 단위는 cm다.
	 */
	void DrawWorldCircle(const GizmoView& view, const Vector3& center, const Vector3& axisA, const Vector3& axisB, float radius)
	{
		Vector3 previous = center + axisA * radius;
		for (int index = 1; index <= CircleSegmentCount; ++index)
		{
			const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(index) / static_cast<float>(CircleSegmentCount);
			const Vector3 current = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
			DrawWorldLine(view, previous, current);
			previous = current;
		}
	}

	/** 길이 1인 direction과 수직이고 서로도 수직인 단위 벡터 두 개를 만든다. */
	void MakePerpendicularAxes(const Vector3& direction, Vector3& outAxisA, Vector3& outAxisB)
	{
		// 방향이 월드 Y축과 거의 나란하면 X축을 기준으로 삼는다.
		const Vector3 reference = std::abs(direction.y) < 0.99f ? Vector3{ 0.0f, 1.0f, 0.0f } : Vector3{ 1.0f, 0.0f, 0.0f };
		outAxisA = reference.Cross(direction).Normalized();
		outAxisB = direction.Cross(outAxisA);
	}

	/** 위치를 중심으로 반지름이 Range인 원을 월드 축 평면마다 하나씩 그린다. */
	void DrawPointLightGizmo(const GizmoView& view, const PointLightComponent& light)
	{
		Vector3 position;
		if (!light.GetLightPosition(position)) { return; }

		const Vector3 axisX{ 1.0f, 0.0f, 0.0f };
		const Vector3 axisY{ 0.0f, 1.0f, 0.0f };
		const Vector3 axisZ{ 0.0f, 0.0f, 1.0f };
		const float range = light.GetRange();
		DrawWorldCircle(view, position, axisX, axisY, range);
		DrawWorldCircle(view, position, axisY, axisZ, range);
		DrawWorldCircle(view, position, axisZ, axisX, range);
	}

	/** 꼭짓점에서 가장자리까지의 길이가 Range이고 반각이 바깥 원뿔 각도인 원뿔을 그린다. */
	void DrawSpotLightGizmo(const GizmoView& view, const SpotLightComponent& light)
	{
		Vector3 position;
		Vector3 direction;
		if (!light.GetLightPose(position, direction)) { return; }
		if (!(direction.Length() > 0.0f)) { return; }
		direction = direction.Normalized();

		Vector3 axisA;
		Vector3 axisB;
		MakePerpendicularAxes(direction, axisA, axisB);

		const float angle = light.GetOuterConeAngleDegrees() * std::numbers::pi_v<float> / 180.0f;
		const float rimRadius = light.GetRange() * std::sin(angle);
		const Vector3 rimCenter = position + direction * (light.GetRange() * std::cos(angle));

		DrawWorldCircle(view, rimCenter, axisA, axisB, rimRadius);
		DrawWorldLine(view, position, rimCenter + axisA * rimRadius);
		DrawWorldLine(view, position, rimCenter - axisA * rimRadius);
		DrawWorldLine(view, position, rimCenter + axisB * rimRadius);
		DrawWorldLine(view, position, rimCenter - axisB * rimRadius);
	}

	/** position에서 빛이 나아가는 방향으로 고정 길이의 화살표를 그린다. */
	void DrawDirectionalLightGizmo(const GizmoView& view, const DirectionalLightComponent& light, const Vector3& position)
	{
		Vector3 direction;
		if (!light.GetLightDirection(direction)) { return; }
		if (!(direction.Length() > 0.0f)) { return; }
		direction = direction.Normalized();

		Vector3 axisA;
		Vector3 axisB;
		MakePerpendicularAxes(direction, axisA, axisB);

		const Vector3 tip = position + direction * ArrowLength;
		const Vector3 headBase = tip - direction * ArrowHeadLength;

		DrawWorldLine(view, position, tip);
		DrawWorldLine(view, tip, headBase + axisA * ArrowHeadRadius);
		DrawWorldLine(view, tip, headBase - axisA * ArrowHeadRadius);
		DrawWorldLine(view, tip, headBase + axisB * ArrowHeadRadius);
		DrawWorldLine(view, tip, headBase - axisB * ArrowHeadRadius);
	}
}

void DrawSelectedLightGizmo(const EditorSelection& selection, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax)
{
	const GameObject* selected = selection.GetSelectedGameObject();
	if (selected == nullptr) { return; }

	const ImVec2 imageSize{ imageMax.x - imageMin.x, imageMax.y - imageMin.y };
	if (imageSize.x <= 0.0f || imageSize.y <= 0.0f) { return; }

	Matrix4x4 projection;
	if (!cameraViewInfo.CalculateProjectionMatrix(imageSize.x / imageSize.y, projection)) { return; }

	const GizmoView view{ cameraViewInfo.CalculateViewMatrix() * projection, imageMin, imageSize, ImGui::GetWindowDrawList() };
	view.drawList->PushClipRect(imageMin, imageMax, true);
	if (const PointLightComponent* point = selected->GetComponent<PointLightComponent>()) { DrawPointLightGizmo(view, *point); }
	if (const SpotLightComponent* spot = selected->GetComponent<SpotLightComponent>()) { DrawSpotLightGizmo(view, *spot); }

	const DirectionalLightComponent* directional = selected->GetComponent<DirectionalLightComponent>();
	const TransformComponent* transform = selected->GetComponent<TransformComponent>();
	if (directional != nullptr && transform != nullptr) { DrawDirectionalLightGizmo(view, *directional, transform->GetWorldPosition()); }
	view.drawList->PopClipRect();
}
