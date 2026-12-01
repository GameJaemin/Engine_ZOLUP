#include "UI/PanelWidget.h"

#include <cassert>
#include <utility>

namespace
{
	bool IsSelfOrAncestor(const Widget& candidate, const Widget& widget)
	{
		for (const Widget* current = &widget; current != nullptr; current = current->GetParent())
		{
			if (current == &candidate) { return true; }
		}
		return false;
	}
}

PanelSlot* PanelWidget::AddChild(std::unique_ptr<Widget> newChild)
{
	if (newChild == nullptr) { return nullptr; }
	// 실패 시 입력을 정리하면 이 패널까지 파괴되므로 반환으로 처리하지 않는다.
	assert(!IsSelfOrAncestor(*newChild, *this) && "패널 자신이나 조상을 자식으로 붙일 수 없다.");
	if (!CanAddMoreChildren()) { return nullptr; }

	std::unique_ptr<PanelSlot> newSlot = CreateSlot(std::move(newChild));
	assert(newSlot != nullptr && &newSlot->GetParent() == this && "CreateSlot은 이 패널을 부모로 하는 슬롯을 만들어야 한다.");
	slots.push_back(std::move(newSlot));
	return slots.back().get();
}

std::unique_ptr<Widget> PanelWidget::RemoveChild(Widget& child)
{
	for (std::vector<std::unique_ptr<PanelSlot>>::iterator it = slots.begin(); it != slots.end(); ++it)
	{
		if (&(*it)->GetContent() != &child) { continue; }

		std::unique_ptr<Widget> removedChild = (*it)->ReleaseContent();
		slots.erase(it);
		return removedChild;
	}
	return nullptr;
}

PanelSlot& PanelWidget::GetSlotAt(std::size_t index)
{
	assert(index < slots.size() && "슬롯 번호가 범위 밖이다.");
	return *slots[index];
}

const PanelSlot& PanelWidget::GetSlotAt(std::size_t index) const
{
	assert(index < slots.size() && "슬롯 번호가 범위 밖이다.");
	return *slots[index];
}

Widget& PanelWidget::GetChildAt(std::size_t index)
{
	return GetSlotAt(index).GetContent();
}

const Widget& PanelWidget::GetChildAt(std::size_t index) const
{
	return GetSlotAt(index).GetContent();
}
