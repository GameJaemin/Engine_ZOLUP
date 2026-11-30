#include "UI/PanelSlot.h"

#include <cassert>
#include <utility>

PanelSlot::PanelSlot(PanelWidget& parentPanel, std::unique_ptr<Widget> newContent) : parent(parentPanel), content(std::move(newContent))
{
	assert(content != nullptr && "PanelSlot은 빈 자식을 담을 수 없다.");
	content->SetSlot(this);
}

std::unique_ptr<Widget> PanelSlot::ReleaseContent()
{
	content->SetSlot(nullptr);
	return std::move(content);
}
