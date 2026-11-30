#include "UI/Widget.h"

#include "UI/PanelSlot.h"

PanelWidget* Widget::GetParent()
{
	if (slot == nullptr) { return nullptr; }
	return &slot->GetParent();
}

const PanelWidget* Widget::GetParent() const
{
	if (slot == nullptr) { return nullptr; }
	return &slot->GetParent();
}

void Widget::SetSlot(PanelSlot* newSlot)
{
	slot = newSlot;
}
