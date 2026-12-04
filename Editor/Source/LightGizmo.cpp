#include "LightGizmo.h"

#include "Camera/CameraViewInfo.h"
#include "Component/DirectionalLightComponent.h"
#include "Component/PointLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Vector3.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <cmath>
#include <numbers>

namespace
{
	constexpr ImU32 LineColor = IM_COL32(244, 220, 144, 255);
	constexpr float LineThickness = 1.5f;
	// Directional 화살표의 치수(cm)다. 월드 크기라서 멀어지면 작게 보인다.
	constexpr float ArrowLength = 100.0f;
	constexpr float ArrowHeadLength = 25.0f;
	constexpr float ArrowHeadRadius = 10.0f;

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

	GizmoView view;
	if (!MakeGizmoView(cameraViewInfo, imageMin, imageMax, LineColor, LineThickness, view)) { return; }

	view.drawList->PushClipRect(imageMin, imageMax, true);
	if (const PointLightComponent* point = selected->GetComponent<PointLightComponent>()) { DrawPointLightGizmo(view, *point); }
	if (const SpotLightComponent* spot = selected->GetComponent<SpotLightComponent>()) { DrawSpotLightGizmo(view, *spot); }

	const DirectionalLightComponent* directional = selected->GetComponent<DirectionalLightComponent>();
	const TransformComponent* transform = selected->GetComponent<TransformComponent>();
	if (directional != nullptr && transform != nullptr) { DrawDirectionalLightGizmo(view, *directional, transform->GetWorldPosition()); }
	view.drawList->PopClipRect();
}
