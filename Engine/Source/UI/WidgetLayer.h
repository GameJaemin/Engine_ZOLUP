#pragma once

#include "Core/Math/Vector2.h"
#include "Input/Key.h"
#include "UI/WidgetDrawList.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

class Geometry;
class InputState;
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

	// 입력
public:
	/**
	 * 이번 프레임의 마우스 버튼 입력을 위젯에 먼저 전달하고, 위젯이 가져간 버튼 입력을 input에서 지운다.
	 * input의 마우스 위치는 이 층을 배치한 뷰포트 출력 대상의 픽셀이어야 한다. Layout 뒤에 호출한다.
	 */
	void ProcessMouseInput(InputState& input);

	/**
	 * 위젯이 가진 마우스 버튼을 모두 놓게 하고(OnMouseCaptureLost), hover 중인 위젯에 OnMouseLeave를 부른다.
	 * 이 층에 입력을 주지 않는 프레임에 호출한다.
	 */
	void ReleaseMouseInput();

private:
	static constexpr std::size_t MouseButtonCount = 3;

	/** point 아래 맨 위 위젯부터 루트 쪽 순서의 경로를 반환한다. 아무 위젯도 없으면 비어 있다. */
	std::vector<Widget*> FindHitPath(const Vector2& point);

	/** point 아래 맨 위 위젯부터 부모 쪽으로 OnMouseButtonDown을 부른다. true를 반환한 위젯을 돌려주고 없으면 nullptr다. */
	Widget* RouteMouseButtonDown(Key button, const Vector2& point);

	/** point 아래 경로로 hover를 갱신한다. 버튼을 가진 위젯이 있으면 그 위젯과 조상만 hover로 본다. nullopt면 모두 나간다. */
	void UpdateHover(const std::optional<Vector2>& point);

	/** widget이 마우스 버튼을 가진 위젯이거나 그 조상이면 true다. 가진 위젯이 없으면 항상 true다. */
	bool IsInCapturePath(const Widget& widget) const;

	/** slot 버튼을 가진 위젯이 트리에 있으면 OnMouseCaptureLost를 부르고, 가진 위젯을 비운다. */
	void LoseMouseCapture(std::size_t slot);

	/** widget이 이 층의 트리에 아직 있으면 true다. 이미 파괴되었을 수 있는 주소라 주소만 비교한다. */
	bool ContainsWidget(const Widget* widget) const;

	// 마우스 버튼마다 그 버튼을 가진 위젯이다. 인덱스는 MouseLeft, MouseRight, MouseMiddle 순서다.
	// 비소유이며, 가진 동안 위젯이 떼어져 파괴되었을 수 있어 부르기 전에 ContainsWidget으로 확인한다.
	std::array<Widget*, MouseButtonCount> mouseCaptures{};

	// 지난 갱신에서 hover로 본 위젯이다. 커서 아래 맨 위 위젯부터 루트 쪽 순서다.
	// 비소유이며, 떼어져 파괴되었을 수 있어 부르기 전에 ContainsWidget으로 확인한다.
	std::vector<Widget*> hoveredWidgets;
};

/**
 * root 트리에서 absolutePoint 아래 가장 위에 그려진, 가장 깊은 위젯을 찾는다. 없으면 nullptr이다.
 * 마지막 Layout의 Geometry로 판단하며, 자식이 부모 영역 밖에 놓여도 찾는다.
 */
Widget* FindTopWidgetAt(Widget& root, const Vector2& absolutePoint);
