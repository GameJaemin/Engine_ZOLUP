#pragma once

#include "UI/WidgetDrawList.h"

#include <cstddef>
#include <memory>
#include <vector>

class Geometry;
class Widget;

/**
 * 부모가 없는 최상위 위젯들을 소유하는 한 층이다. 나중에 추가한 위젯이 위에 놓인다.
 * 층의 수명은 소유자가 정한다. 메인 스레드에서 사용한다.
 */
class WidgetLayer
{
public:
	WidgetLayer();
	~WidgetLayer();

	WidgetLayer(const WidgetLayer&) = delete;
	WidgetLayer& operator=(const WidgetLayer&) = delete;
	WidgetLayer(WidgetLayer&&) = delete;
	WidgetLayer& operator=(WidgetLayer&&) = delete;

	/** 최상위 위젯을 맨 위에 추가하고 빌려준다. nullptr이면 nullptr를 반환한다. 이미 패널에 속한 위젯은 받지 않는다. */
	Widget* AddRootWidget(std::unique_ptr<Widget> widget);

	/** 최상위 위젯을 빼고 소유권을 돌려준다. 이 층의 최상위 위젯이 아니면 nullptr를 반환한다. */
	std::unique_ptr<Widget> RemoveRootWidget(Widget& widget);

	/** 모든 최상위 위젯을 rootGeometry 영역 전체에 배치한다. 위젯마다 Prepass 뒤 Layout한다. */
	void Layout(const Geometry& rootGeometry);

	/** 모든 최상위 위젯의 그리기 요소를 아래에서 위 순서로 drawList 뒤에 넣는다. Layout 뒤에 호출한다. */
	void Paint(WidgetDrawList& drawList) const;

	std::size_t GetRootWidgetCount() const { return rootWidgets.size(); }

	/** index 0이 맨 아래다. index는 GetRootWidgetCount()보다 작아야 한다. */
	Widget& GetRootWidgetAt(std::size_t index);
	const Widget& GetRootWidgetAt(std::size_t index) const;

private:
	// 앞쪽이 아래, 뒤쪽이 위다.
	std::vector<std::unique_ptr<Widget>> rootWidgets;
};
