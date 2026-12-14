#include "ColliderVisualizer.h"

#include "Component/ColliderComponent.h"
#include "Component/TransformComponent.h"
#include "ComponentVisualizer.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector3.h"
#include "GameObject.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <algorithm>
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

	/** 선택한 객체와 그 자손의 콜라이더를 그린다. 숨긴 객체와 꺼진 객체는 등록부가 이미 걸렀다. 꺼진 객체는 물리 바디가 없다. */
	void DrawColliderLines(const Component& component, GizmoView view, VisualizerSelection selection)
	{
		if (selection == VisualizerSelection::None) { return; }
		const TransformComponent* transform = component.GetGameObject()->GetComponent<TransformComponent>();
		if (transform == nullptr) { return; }

		view.color = LineColor;
		view.thickness = LineThickness;

		// 물리에 넘기는 값과 같은 배치와 모양이라 화면의 범위가 실제 충돌 범위와 같다.
		const ColliderComponent& collider = static_cast<const ColliderComponent&>(component);
		const PhysicsBodySettings body = collider.MakeBodySettings(transform->GetWorldTransform());
		const Matrix4x4 shapeMatrix = MakeShapeMatrix(body);
		if (const PhysicsBoxShape* box = std::get_if<PhysicsBoxShape>(&body.shape.shape))
		{
			DrawWorldBox(view, shapeMatrix, box->halfExtentsCm);
		}
		else if (const PhysicsCapsuleShape* capsule = std::get_if<PhysicsCapsuleShape>(&body.shape.shape))
		{
			DrawCapsuleCollider(view, shapeMatrix, capsule->radiusCm, capsule->halfHeightCm);
		}
	}
}

bool RegisterColliderVisualizer(ComponentVisualizerRegistry& registry)
{
	return registry.Register<ColliderComponent>({ .showName = "Collider", .showCategory = "Components", .drawLines = DrawColliderLines });
}
