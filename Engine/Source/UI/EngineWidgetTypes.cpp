#include "EngineWidgetTypes.h"

#include "Font.h"
#include "Reflection/TypeRegistry.h"
#include "Texture/Sprite.h"
#include "UI/Button.h"
#include "UI/ButtonSlot.h"
#include "UI/CanvasPanel.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"

#include <cfloat>

namespace
{
	// Anchors는 Vector2 두 개를 묶은 구조체라 필드 두 개로 나눈다. 한쪽을 바꿀 때 다른 쪽은 그대로 둔다.
	Vector2 GetAnchorMinimum(const CanvasPanelSlot& slot) { return slot.GetAnchors().minimum; }
	Vector2 GetAnchorMaximum(const CanvasPanelSlot& slot) { return slot.GetAnchors().maximum; }

	void SetAnchorMinimum(CanvasPanelSlot& slot, const Vector2& value)
	{
		Anchors anchors = slot.GetAnchors();
		anchors.minimum = value;
		slot.SetAnchors(anchors);
	}

	void SetAnchorMaximum(CanvasPanelSlot& slot, const Vector2& value)
	{
		Anchors anchors = slot.GetAnchors();
		anchors.maximum = value;
		slot.SetAnchors(anchors);
	}

	// 정렬 enum은 선언 순서의 int로 저장한다. 범위 밖 값은 거부한다.
	int GetHorizontalAlignment(const ButtonSlot& slot) { return static_cast<int>(slot.GetHorizontalAlignment()); }
	int GetVerticalAlignment(const ButtonSlot& slot) { return static_cast<int>(slot.GetVerticalAlignment()); }

	bool SetHorizontalAlignment(ButtonSlot& slot, const int& value)
	{
		if (value < 0 || value > static_cast<int>(HorizontalAlignment::Right)) { return false; }
		slot.SetHorizontalAlignment(static_cast<HorizontalAlignment>(value));
		return true;
	}

	bool SetVerticalAlignment(ButtonSlot& slot, const int& value)
	{
		if (value < 0 || value > static_cast<int>(VerticalAlignment::Bottom)) { return false; }
		slot.SetVerticalAlignment(static_cast<VerticalAlignment>(value));
		return true;
	}

	// 필드는 에디터 Details에 등록 순서대로 보인다. 내용, 그릴 재료(스프라이트, 폰트), 크기, 색, 투명도, 동작 순으로 등록한다.
	bool RegisterWidgets(TypeRegistry<Widget>& registry)
	{
		if (registry.Register<ImageWidget, Widget>("ImageWidget") == nullptr) { return false; }
		if (!registry.AddField<ImageWidget>("sprite", &ImageWidget::GetSprite, &ImageWidget::SetSprite)) { return false; }
		if (!registry.AddField<ImageWidget>("imageSize", &ImageWidget::GetImageSize, &ImageWidget::SetImageSize, { .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }
		if (!registry.AddField<ImageWidget>("color", &ImageWidget::GetColor, &ImageWidget::SetColor, { .isColor = true })) { return false; }
		if (!registry.AddField<ImageWidget>("alpha", &ImageWidget::GetAlpha, &ImageWidget::SetAlpha, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
		// 모두 0이면 9-slice를 쓰지 않는다. 단위는 스프라이트 텍스처 픽셀이다.
		if (!registry.AddField<ImageWidget>("sliceMargin", &ImageWidget::GetSliceMargin, &ImageWidget::SetSliceMargin, { .displayName = "Slice Margin (left, top, right, bottom)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX })) { return false; }

		if (registry.Register<TextBlock, Widget>("TextBlock") == nullptr) { return false; }
		if (!registry.AddField<TextBlock>("text", &TextBlock::GetText, &TextBlock::SetText)) { return false; }
		if (!registry.AddField<TextBlock>("font", &TextBlock::GetFont, &TextBlock::SetFont)) { return false; }
		if (!registry.AddField<TextBlock>("fontSize", &TextBlock::GetFontSize, &TextBlock::SetFontSize, { .dragSpeed = 0.5f, .minValue = 1.0f, .maxValue = FLT_MAX })) { return false; }
		if (!registry.AddField<TextBlock>("bold", &TextBlock::IsBold, &TextBlock::SetBold)) { return false; }
		if (!registry.AddField<TextBlock>("color", &TextBlock::GetColor, &TextBlock::SetColor, { .isColor = true })) { return false; }
		if (!registry.AddField<TextBlock>("alpha", &TextBlock::GetAlpha, &TextBlock::SetAlpha, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }

		if (registry.Register<CanvasPanel, Widget>("CanvasPanel") == nullptr) { return false; }

		if (registry.Register<Button, Widget>("Button") == nullptr) { return false; }
		if (!registry.AddField<Button>("sprite", &Button::GetSprite, &Button::SetSprite)) { return false; }
		if (!registry.AddField<Button>("normalColor", &Button::GetNormalColor, &Button::SetNormalColor, { .isColor = true })) { return false; }
		if (!registry.AddField<Button>("hoveredColor", &Button::GetHoveredColor, &Button::SetHoveredColor, { .isColor = true })) { return false; }
		if (!registry.AddField<Button>("pressedColor", &Button::GetPressedColor, &Button::SetPressedColor, { .isColor = true })) { return false; }
		if (!registry.AddField<Button>("disabledColor", &Button::GetDisabledColor, &Button::SetDisabledColor, { .isColor = true })) { return false; }
		if (!registry.AddField<Button>("alpha", &Button::GetAlpha, &Button::SetAlpha, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
		if (!registry.AddField<Button>("enabled", &Button::IsEnabled, &Button::SetEnabled)) { return false; }

		return true;
	}

	bool RegisterSlots(TypeRegistry<PanelSlot>& registry)
	{
		// 슬롯은 기본 생성자가 없어 등록부가 만들지 않는다. 패널의 AddChild가 만들고 등록부는 필드만 읽고 쓴다.
		if (registry.Register<CanvasPanelSlot, PanelSlot>("CanvasPanelSlot") == nullptr) { return false; }
		if (!registry.AddField<CanvasPanelSlot>("anchorMinimum", &GetAnchorMinimum, &SetAnchorMinimum, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
		if (!registry.AddField<CanvasPanelSlot>("anchorMaximum", &GetAnchorMaximum, &SetAnchorMaximum, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f })) { return false; }
		// 한 점 축에서는 left, top이 위치이고 right, bottom이 크기다. 늘어나는 축에서는 앵커 경계에서 안쪽으로 들인 거리다.
		if (!registry.AddField<CanvasPanelSlot>("offsets", &CanvasPanelSlot::GetOffsets, &CanvasPanelSlot::SetOffsets, { .displayName = "Offsets (left, top, right, bottom)", .dragSpeed = 1.0f })) { return false; }
		if (!registry.AddField<CanvasPanelSlot>("alignment", &CanvasPanelSlot::GetAlignment, &CanvasPanelSlot::SetAlignment, { .dragSpeed = 0.01f })) { return false; }
		if (!registry.AddField<CanvasPanelSlot>("sizeToContent", &CanvasPanelSlot::IsSizeToContent, &CanvasPanelSlot::SetSizeToContent)) { return false; }

		if (registry.Register<ButtonSlot, PanelSlot>("ButtonSlot") == nullptr) { return false; }
		if (!registry.AddField<ButtonSlot>("padding", &ButtonSlot::GetPadding, &ButtonSlot::SetPadding, { .displayName = "Padding (left, top, right, bottom)", .dragSpeed = 1.0f })) { return false; }
		if (!registry.AddField<ButtonSlot>("horizontalAlignment", &GetHorizontalAlignment, &SetHorizontalAlignment, { .enumNames = { "Fill", "Left", "Center", "Right" } })) { return false; }
		if (!registry.AddField<ButtonSlot>("verticalAlignment", &GetVerticalAlignment, &SetVerticalAlignment, { .enumNames = { "Fill", "Top", "Center", "Bottom" } })) { return false; }

		return true;
	}
}

bool RegisterEngineWidgetTypes(TypeRegistry<Widget>& widgets, TypeRegistry<PanelSlot>& slots)
{
	return RegisterWidgets(widgets) && RegisterSlots(slots);
}
