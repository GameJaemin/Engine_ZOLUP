#include "UI/ButtonSlot.h"

#include "UI/Button.h"

#include <utility>

ButtonSlot::ButtonSlot(Button& parentButton, std::unique_ptr<Widget> newContent) : PanelSlot(parentButton, std::move(newContent))
{
}

void ButtonSlot::SetPadding(const Margin& newPadding)
{
	padding = newPadding;
}

void ButtonSlot::SetHorizontalAlignment(HorizontalAlignment newAlignment)
{
	horizontalAlignment = newAlignment;
}

void ButtonSlot::SetVerticalAlignment(VerticalAlignment newAlignment)
{
	verticalAlignment = newAlignment;
}
