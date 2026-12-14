#include "WidgetComponent.h"

#include "GameObject.h"
#include "UI/Widget.h"
#include "UI/WidgetTree.h"
#include "World.h"

#include <cmath>
#include <utility>

WidgetComponent::WidgetComponent() = default;
WidgetComponent::~WidgetComponent() = default;

void WidgetComponent::BeginPlay()
{
	Component::BeginPlay();

	GameObject* owner = GetGameObject();
	// Missing 파일은 읽을 때 이미 경고를 남겼으므로 여기서는 조용히 건너뛴다.
	if (owner == nullptr || !IsAssetUsable(widgetTree)) { return; }

	// 실패 이유는 InstantiateWidgetTree가 남긴다.
	widget = InstantiateWidgetTree(*widgetTree);
	if (widget == nullptr) { return; }

	owner->GetWorld().GetWorldWidgetScreenLayer().AddComponent(*this);
}

void WidgetComponent::EndPlay()
{
	if (GameObject* owner = GetGameObject()) { owner->GetWorld().GetWorldWidgetScreenLayer().RemoveComponent(*this); }
	widget.reset();
	Component::EndPlay();
}

void WidgetComponent::SetWidgetTree(std::shared_ptr<const WidgetTree> newWidgetTree)
{
	widgetTree = std::move(newWidgetTree);
}

bool WidgetComponent::SetOffset(const Vector3& newOffset)
{
	if (!std::isfinite(newOffset.x) || !std::isfinite(newOffset.y) || !std::isfinite(newOffset.z)) { return false; }

	offset = newOffset;
	return true;
}

bool WidgetComponent::SetDrawSize(const Vector2& newDrawSize)
{
	// 양수 비교와 같은 방식으로 음수와 NaN을 함께 거른다.
	if (!(newDrawSize.x >= 0.0f) || !(newDrawSize.y >= 0.0f)) { return false; }
	if (!std::isfinite(newDrawSize.x) || !std::isfinite(newDrawSize.y)) { return false; }

	drawSize = newDrawSize;
	return true;
}

bool WidgetComponent::SetPivot(const Vector2& newPivot)
{
	if (!std::isfinite(newPivot.x) || !std::isfinite(newPivot.y)) { return false; }

	pivot = newPivot;
	return true;
}

void WidgetComponent::SetEnabled(bool enabled)
{
	isEnabled = enabled;
}
