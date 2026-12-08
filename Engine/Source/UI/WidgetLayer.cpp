#include "UI/WidgetLayer.h"

#include "UI/Widget.h"

#include <algorithm>
#include <cassert>
#include <utility>

WidgetLayer::WidgetLayer() = default;
WidgetLayer::~WidgetLayer() = default;

Widget* WidgetLayer::AddRootWidget(std::unique_ptr<Widget> widget)
{
	if (!widget) { return nullptr; }

	// 패널의 슬롯이 이미 소유한 위젯을 또 소유하면 두 곳에서 파괴된다.
	assert(widget->GetSlot() == nullptr && "패널에 속한 위젯은 최상위로 추가할 수 없다.");

	Widget* added = widget.get();
	rootWidgets.push_back(std::move(widget));
	return added;
}

std::unique_ptr<Widget> WidgetLayer::RemoveRootWidget(Widget& widget)
{
	const auto found = std::find_if(rootWidgets.begin(), rootWidgets.end(),
		[&widget](const std::unique_ptr<Widget>& rootWidget) { return rootWidget.get() == &widget; });
	if (found == rootWidgets.end()) { return nullptr; }

	std::unique_ptr<Widget> removed = std::move(*found);
	rootWidgets.erase(found);
	return removed;
}

void WidgetLayer::Layout(const Geometry& rootGeometry)
{
	for (const std::unique_ptr<Widget>& rootWidget : rootWidgets)
	{
		rootWidget->Prepass(rootGeometry.GetAbsoluteScale());
		rootWidget->Layout(rootGeometry);
	}
}

void WidgetLayer::Paint(WidgetDrawList& drawList) const
{
	for (const std::unique_ptr<Widget>& rootWidget : rootWidgets)
	{
		rootWidget->Paint(drawList);
	}
}

Widget& WidgetLayer::GetRootWidgetAt(std::size_t index)
{
	assert(index < rootWidgets.size() && "최상위 위젯 index가 범위를 벗어났다.");
	return *rootWidgets[index];
}

const Widget& WidgetLayer::GetRootWidgetAt(std::size_t index) const
{
	assert(index < rootWidgets.size() && "최상위 위젯 index가 범위를 벗어났다.");
	return *rootWidgets[index];
}
