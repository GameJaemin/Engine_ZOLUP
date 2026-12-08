#include "UI/Widget.h"

#include "UI/PanelSlot.h"

#include <cassert>
#include <cstdlib>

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

Widget& Widget::GetChildAt(std::size_t)
{
	assert(false && "자식이 없는 위젯이다.");
	std::abort();
}

const Widget& Widget::GetChildAt(std::size_t) const
{
	assert(false && "자식이 없는 위젯이다.");
	std::abort();
}

void Widget::Prepass(float layoutScale)
{
	// 부모의 원하는 크기는 자식의 원하는 크기로 정해지므로 자식을 먼저 계산한다.
	// 지금은 자식의 배율이 부모와 같다. 자식을 확대, 축소하는 패널이 생기면 그 배율을 곱해 넘긴다.
	const std::size_t childCount = GetChildCount();
	for (std::size_t index = 0; index < childCount; ++index)
	{
		GetChildAt(index).Prepass(layoutScale);
	}

	desiredSize = ComputeDesiredSize(layoutScale);
}

void Widget::Layout(const Geometry& allottedGeometry)
{
	cachedGeometry = allottedGeometry;

	const std::size_t childCount = GetChildCount();
	if (childCount == 0) { return; }

	// 자식의 자리는 부모의 자리 안에서 정해지므로 부모를 먼저 배치한다.
	std::vector<Geometry> childGeometries;
	childGeometries.reserve(childCount);
	ArrangeChildren(allottedGeometry, childGeometries);
	assert(childGeometries.size() == childCount && "ArrangeChildren은 자식마다 Geometry를 하나씩 넣어야 한다.");

	for (std::size_t index = 0; index < childCount; ++index)
	{
		GetChildAt(index).Layout(childGeometries[index]);
	}
}

void Widget::Paint(WidgetDrawList& drawList) const
{
	// 먼저 넣은 요소가 아래에 깔리므로 자신을 넣은 뒤 자식을 넣는다.
	PaintSelf(drawList);

	const std::size_t childCount = GetChildCount();
	for (std::size_t index = 0; index < childCount; ++index)
	{
		GetChildAt(index).Paint(drawList);
	}
}
