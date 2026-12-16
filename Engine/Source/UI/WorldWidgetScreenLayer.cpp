#include "WorldWidgetScreenLayer.h"

#include "Camera/CameraViewInfo.h"
#include "Component/TransformComponent.h"
#include "Component/WidgetComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "GameObject.h"
#include "UI/Geometry.h"
#include "UI/Widget.h"

#include <algorithm>

void WorldWidgetScreenLayer::AddComponent(WidgetComponent& component)
{
	if (std::ranges::find(components, &component) != components.end()) { return; }
	components.push_back(&component);
}

void WorldWidgetScreenLayer::RemoveComponent(WidgetComponent& component)
{
	std::erase(components, &component);
}

void WorldWidgetScreenLayer::Layout(const Geometry& rootGeometry, const CameraViewInfo& camera)
{
	placedWidgets.clear();
	const Vector2 rootSize = rootGeometry.GetLocalSize();
	const Matrix4x4 viewMatrix = camera.CalculateViewMatrix();

	for (WidgetComponent* component : components)
	{
		if (!component->IsEnabled() || !component->IsOwnerVisible()) { continue; }

		const TransformComponent* transform = component->GetGameObject()->GetComponent<TransformComponent>();
		if (transform == nullptr) { continue; }

		// offset은 소유자 기준이므로 회전과 배율을 함께 적용한다.
		const Vector3 worldPoint = transform->GetWorldMatrix().TransformPoint(component->GetOffset());
		Vector2 anchor;
		// 카메라 뒤면 false다.
		if (!camera.ProjectWorldToScreen(worldPoint, rootSize, anchor)) { continue; }

		Widget& widget = *component->GetWidget();
		widget.Prepass(rootGeometry.GetAbsoluteScale());

		// drawSize가 0인 축은 위젯이 원하는 크기를 쓴다.
		Vector2 size = component->GetDrawSize();
		if (size.x <= 0.0f) { size.x = widget.GetDesiredSize().x; }
		if (size.y <= 0.0f) { size.y = widget.GetDesiredSize().y; }

		const Vector2 pivot = component->GetPivot();
		const Vector2 topLeft{ anchor.x - size.x * pivot.x, anchor.y - size.y * pivot.y };
		widget.Layout(rootGeometry.MakeChild(size, LayoutTransform{ 1.0f, topLeft }));

		placedWidgets.push_back({ &widget, viewMatrix.TransformPoint(worldPoint).z });
	}

	// 먼 것이 아래에 오도록 먼 것부터 그린다. 거리가 같으면 등록 순서를 지킨다.
	std::ranges::stable_sort(placedWidgets, [](const PlacedWidget& a, const PlacedWidget& b) { return a.viewDepth > b.viewDepth; });
}

void WorldWidgetScreenLayer::Paint(WidgetDrawList& drawList) const
{
	for (const PlacedWidget& placed : placedWidgets) { placed.widget->Paint(drawList); }
}
