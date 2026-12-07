#include "ColliderGizmo.h"

#include "Component/ColliderComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector3.h"
#include "EditorSelection.h"
#include "EditorVisibility.h"
#include "GameObject.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <memory>
#include <numbers>
#include <variant>

namespace
{
	// 라이트 표시(연노랑)와 메시 외곽선(주황)과 구분되는 초록이다.
	constexpr ImU32 LineColor = IM_COL32(25, 255, 50, 255);
	constexpr float LineThickness = 2.0f;

	/** 바디 원점의 모양 중심을 원점으로, 바디 회전을 축으로 하는 행렬이다. 배율은 모양 크기에 이미 들어 있어 넣지 않는다. */
	Matrix4x4 MakeShapeMatrix(const PhysicsBodySettings& body)
	{
		return Matrix4x4::CreateTranslation(body.shape.centerCm)
			* Matrix4x4::CreateFromQuaternion(body.rotation)
			* Matrix4x4::CreateTranslation(body.positionCm);
	}

	/** 모양 중심 기준 반크기 halfExtents(cm)인 박스의 모서리 12개를 그린다. */
	void DrawBoxCollider(const GizmoView& view, const Matrix4x4& shapeMatrix, const Vector3& halfExtents)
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
			corners[index] = shapeMatrix.TransformPoint(local);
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

	/** 모양 중심에서 Y축으로 선 캡슐을 그린다. halfHeight는 중심에서 끝까지(반구 포함)의 거리(cm)다. */
	void DrawCapsuleCollider(const GizmoView& view, const Matrix4x4& shapeMatrix, float radius, float halfHeight)
	{
		const Vector3 center = shapeMatrix.TransformPoint({ 0.0f, 0.0f, 0.0f });
		// 회전만 적용한 축 방향이다. 길이는 1이다.
		const Vector3 axisX = shapeMatrix.TransformPoint({ 1.0f, 0.0f, 0.0f }) - center;
		const Vector3 axisY = shapeMatrix.TransformPoint({ 0.0f, 1.0f, 0.0f }) - center;
		const Vector3 axisZ = shapeMatrix.TransformPoint({ 0.0f, 0.0f, 1.0f }) - center;

		// 반구 중심이 모양 중심에서 떨어진 거리다. halfHeight가 radius 이하이면 0이라 구가 된다.
		const float cylinderHalf = (std::max)(0.0f, halfHeight - radius);
		const Vector3 top = center + axisY * cylinderHalf;
		const Vector3 bottom = center - axisY * cylinderHalf;
		const float pi = std::numbers::pi_v<float>;

		DrawWorldCircle(view, top, axisX, axisZ, radius);
		if (cylinderHalf > 0.0f)
		{
			DrawWorldCircle(view, bottom, axisX, axisZ, radius);
			DrawWorldLine(view, top + axisX * radius, bottom + axisX * radius);
			DrawWorldLine(view, top - axisX * radius, bottom - axisX * radius);
			DrawWorldLine(view, top + axisZ * radius, bottom + axisZ * radius);
			DrawWorldLine(view, top - axisZ * radius, bottom - axisZ * radius);
		}

		// 0부터 Pi는 +Y 쪽 반원, Pi부터 2Pi는 -Y 쪽 반원이다.
		DrawWorldArc(view, top, axisX, axisY, radius, 0.0f, pi);
		DrawWorldArc(view, top, axisZ, axisY, radius, 0.0f, pi);
		DrawWorldArc(view, bottom, axisX, axisY, radius, pi, 2.0f * pi);
		DrawWorldArc(view, bottom, axisZ, axisY, radius, pi, 2.0f * pi);
	}

	/** gameObject와 모든 자손의 콜라이더를 그린다. 숨긴 객체와 꺼진 객체는 건너뛰되 그 자손은 각자 판단한다. */
	void DrawColliders(const GizmoView& view, const EditorVisibility& visibility, const GameObject& gameObject)
	{
		const TransformComponent* transform = gameObject.GetComponent<TransformComponent>();
		// 꺼진 객체는 물리 바디가 없으므로 범위를 그리지 않는다.
		if (transform != nullptr && !visibility.IsHidden(gameObject) && gameObject.IsActiveInHierarchy())
		{
			for (const std::unique_ptr<Component>& component : gameObject.GetComponents())
			{
				const ColliderComponent* collider = dynamic_cast<const ColliderComponent*>(component.get());
				if (collider == nullptr) { continue; }

				// 물리에 넘기는 값과 같은 배치와 모양이라 화면의 범위가 실제 충돌 범위와 같다.
				const PhysicsBodySettings body = collider->MakeBodySettings(transform->GetWorldTransform());
				const Matrix4x4 shapeMatrix = MakeShapeMatrix(body);
				if (const PhysicsBoxShape* box = std::get_if<PhysicsBoxShape>(&body.shape.shape))
				{
					DrawBoxCollider(view, shapeMatrix, box->halfExtentsCm);
				}
				else if (const PhysicsCapsuleShape* capsule = std::get_if<PhysicsCapsuleShape>(&body.shape.shape))
				{
					DrawCapsuleCollider(view, shapeMatrix, capsule->radiusCm, capsule->halfHeightCm);
				}
			}
		}

		for (const GameObject* child : gameObject.GetChildren())
		{
			DrawColliders(view, visibility, *child);
		}
	}
}

void DrawSelectedColliderGizmo(const EditorSelection& selection, const EditorVisibility& visibility, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax)
{
	if (selection.GetSelectedGameObjects().empty()) { return; }

	GizmoView view;
	if (!MakeGizmoView(cameraViewInfo, imageMin, imageMax, LineColor, LineThickness, view)) { return; }

	view.drawList->PushClipRect(imageMin, imageMax, true);
	for (const GameObject* selected : selection.GetSelectedGameObjects())
	{
		// 선택된 조상이 자손까지 그리므로 같은 콜라이더를 두 번 그리지 않는다.
		if (selection.HasSelectedAncestor(*selected)) { continue; }
		DrawColliders(view, visibility, *selected);
	}
	view.drawList->PopClipRect();
}
