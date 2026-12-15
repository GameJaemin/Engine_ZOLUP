#include "UI/Button.h"

#include "Texture/Sprite.h"
#include "UI/ButtonSlot.h"

#include <algorithm>
#include <utility>

namespace
{
	// 한 축의 배치 결과다. 버튼 위젯 기준 단위다.
	struct AxisLayout
	{
		float position = 0.0f;
		float size = 0.0f;
	};

	// 한 축의 내용 자리다. start는 Padding 시작 쪽 값, available은 Padding을 뺀 폭이다.
	// alignmentRatio는 남는 공간에서 어디에 둘지(0 시작, 0.5 가운데, 1 끝)이며 fill이면 쓰지 않는다.
	AxisLayout ArrangeAxis(bool fill, float alignmentRatio, float start, float available, float desired)
	{
		if (fill) { return AxisLayout{ start, available }; }
		const float size = std::min(desired, available);
		return AxisLayout{ start + (available - size) * alignmentRatio, size };
	}

	float ToRatio(HorizontalAlignment alignment)
	{
		switch (alignment)
		{
		case HorizontalAlignment::Center: return 0.5f;
		case HorizontalAlignment::Right: return 1.0f;
		default: return 0.0f;
		}
	}

	float ToRatio(VerticalAlignment alignment)
	{
		switch (alignment)
		{
		case VerticalAlignment::Center: return 0.5f;
		case VerticalAlignment::Bottom: return 1.0f;
		default: return 0.0f;
		}
	}
}

ButtonSlot* Button::AddChildToButton(std::unique_ptr<Widget> newChild)
{
	// CreateSlot이 항상 ButtonSlot을 만들므로 안전하다.
	return static_cast<ButtonSlot*>(AddChild(std::move(newChild)));
}

void Button::SetEnabled(bool newEnabled)
{
	isEnabled = newEnabled;
}

void Button::SetSprite(std::shared_ptr<const Sprite> newSprite)
{
	sprite = std::move(newSprite);
}

void Button::SetNormalColor(const Vector3& newColor)
{
	normalColor = newColor;
}

void Button::SetHoveredColor(const Vector3& newColor)
{
	hoveredColor = newColor;
}

void Button::SetPressedColor(const Vector3& newColor)
{
	pressedColor = newColor;
}

void Button::SetDisabledColor(const Vector3& newColor)
{
	disabledColor = newColor;
}

void Button::SetAlpha(float newAlpha)
{
	alpha = newAlpha;
}

bool Button::OnMouseButtonDown(Key key, const Vector2&)
{
	if (key != Key::MouseLeft) { return false; }
	// 꺼졌어도 소비해 뒤의 부모나 게임이 받지 않게 한다. 대신 눌림으로 보지 않아 뗄 때 클릭하지 않는다.
	if (isEnabled) { isPressed = true; }
	return true;
}

void Button::OnMouseButtonUp(Key key, const Vector2& absolutePosition)
{
	if (key != Key::MouseLeft) { return; }
	const bool wasPressed = isPressed;
	isPressed = false;
	if (!wasPressed || !isEnabled || !GetCachedGeometry().IsUnderLocation(absolutePosition) || !OnClicked) { return; }

	// 콜백 안에서 이 버튼이 지워지면 OnClicked 자신도 파괴되므로, 복사본을 불러 실행 중인 함수 객체를 지킨다.
	// 이 줄 뒤에는 멤버를 쓰지 않는다.
	const std::function<void()> callback = OnClicked;
	callback();
}

void Button::OnMouseCaptureLost(Key key)
{
	if (key == Key::MouseLeft) { isPressed = false; }
}

void Button::OnMouseEnter()
{
	isHovered = true;
}

void Button::OnMouseLeave()
{
	isHovered = false;
}

std::unique_ptr<PanelSlot> Button::CreateSlot(std::unique_ptr<Widget> newChild)
{
	return std::make_unique<ButtonSlot>(*this, std::move(newChild));
}

Vector2 Button::ComputeDesiredSize(float) const
{
	// 내용의 원하는 크기에 Padding을 더한다. 내용이 없으면 0이다.
	const ButtonSlot* slot = GetButtonSlot();
	if (slot == nullptr) { return Vector2{}; }

	const Margin& padding = slot->GetPadding();
	const Vector2& contentSize = slot->GetContent().GetDesiredSize();
	return Vector2{ contentSize.x + padding.left + padding.right, contentSize.y + padding.top + padding.bottom };
}

void Button::ArrangeChildren(const Geometry& allottedGeometry, std::vector<Geometry>& outChildGeometries) const
{
	const ButtonSlot* slot = GetButtonSlot();
	if (slot == nullptr) { return; }

	const Margin& padding = slot->GetPadding();
	const Vector2& buttonSize = allottedGeometry.GetLocalSize();
	const Vector2& contentSize = slot->GetContent().GetDesiredSize();
	// 버튼이 Padding보다 작으면 내용 자리는 0이다.
	const float availableWidth = std::max(0.0f, buttonSize.x - padding.left - padding.right);
	const float availableHeight = std::max(0.0f, buttonSize.y - padding.top - padding.bottom);

	const HorizontalAlignment horizontal = slot->GetHorizontalAlignment();
	const VerticalAlignment vertical = slot->GetVerticalAlignment();
	const AxisLayout x = ArrangeAxis(horizontal == HorizontalAlignment::Fill, ToRatio(horizontal), padding.left, availableWidth, contentSize.x);
	const AxisLayout y = ArrangeAxis(vertical == VerticalAlignment::Fill, ToRatio(vertical), padding.top, availableHeight, contentSize.y);
	outChildGeometries.push_back(allottedGeometry.MakeChild(Vector2{ x.size, y.size }, LayoutTransform{ 1.0f, Vector2{ x.position, y.position } }));
}

void Button::PaintSelf(WidgetDrawList& drawList) const
{
	const Geometry& geometry = GetCachedGeometry();

	WidgetDrawElement element;
	element.position = geometry.GetAbsolutePosition();
	element.size = geometry.GetAbsoluteSize();
	if (sprite != nullptr)
	{
		// 파일을 찾지 못한 스프라이트는 텍스처가 없어 흰 사각형이 되므로, Missing 텍스처처럼 그리지 않는다.
		if (sprite->IsMissing()) { return; }
		element.texture = sprite->GetTexture();
		element.uvPosition = sprite->GetUvPosition();
		element.uvSize = sprite->GetUvSize();
	}
	element.color = GetCurrentColor();
	element.alpha = alpha;
	drawList.push_back(std::move(element));
}

const Vector3& Button::GetCurrentColor() const
{
	if (!isEnabled) { return disabledColor; }
	if (isPressed) { return pressedColor; }
	if (isHovered) { return hoveredColor; }
	return normalColor;
}

const ButtonSlot* Button::GetButtonSlot() const
{
	// CreateSlot이 항상 ButtonSlot을 만들므로 안전하다.
	if (GetSlotCount() == 0) { return nullptr; }
	return static_cast<const ButtonSlot*>(&GetSlotAt(0));
}
