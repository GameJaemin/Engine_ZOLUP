#include "UI/WidgetLayer.h"

#include "Input/InputState.h"
#include "UI/PanelWidget.h"
#include "UI/Widget.h"

#include <algorithm>
#include <cassert>
#include <optional>
#include <utility>

namespace
{
	// 마우스 버튼 키를 가져감 칸 번호로 바꾼다. 마우스 버튼이 아니면 std::nullopt다.
	std::optional<std::size_t> ToMouseButtonSlot(Key key)
	{
		if (key < Key::MouseLeft || key > Key::MouseMiddle) { return std::nullopt; }
		return static_cast<std::size_t>(key) - static_cast<std::size_t>(Key::MouseLeft);
	}

	Key ToMouseButtonKey(std::size_t slot)
	{
		return static_cast<Key>(static_cast<std::size_t>(Key::MouseLeft) + slot);
	}

	Vector2 ToVector2(const MouseCoordinates& coordinates)
	{
		return Vector2{ static_cast<float>(coordinates.x), static_cast<float>(coordinates.y) };
	}

	// 위에 그려지는 것부터 point 아래의 가장 깊은 위젯을 찾는다. 그리기는 자신 다음 자식 앞부터이므로 반대로 본다.
	// 자식이 부모 영역 밖에 놓여도 찾는다.
	Widget* FindTopWidgetAt(Widget& widget, const Vector2& point)
	{
		for (std::size_t index = widget.GetChildCount(); index > 0; --index)
		{
			if (Widget* hit = FindTopWidgetAt(widget.GetChildAt(index - 1), point)) { return hit; }
		}
		return widget.GetCachedGeometry().IsUnderLocation(point) ? &widget : nullptr;
	}

	bool IsInTree(const Widget& root, const Widget* target)
	{
		if (&root == target) { return true; }

		const std::size_t childCount = root.GetChildCount();
		for (std::size_t index = 0; index < childCount; ++index)
		{
			if (IsInTree(root.GetChildAt(index), target)) { return true; }
		}
		return false;
	}
}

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

void WidgetLayer::ProcessMouseInput(InputState& input)
{
	static_assert(static_cast<std::size_t>(Key::MouseMiddle) - static_cast<std::size_t>(Key::MouseLeft) + 1 == MouseButtonCount,
		"마우스 버튼 키는 MouseLeft, MouseRight, MouseMiddle 순서로 붙어 있어야 한다.");

	// 이번 프레임에 위젯이 누름이나 뗌을 가져간 버튼이다.
	std::array<bool, MouseButtonCount> consumedThisFrame{};
	const std::optional<MouseCoordinates> mouse = input.GetMousePosition();

	// 위젯 콜백은 input을 바꾸지 않으므로 이벤트 목록을 그대로 돈다. 지우기는 다 돈 뒤에 한다.
	for (const KeyEvent& keyEvent : input.GetFrameEvents())
	{
		const std::optional<std::size_t> slot = ToMouseButtonSlot(keyEvent.key);
		if (!slot.has_value()) { continue; }

		if (keyEvent.type == KeyEventType::Pressed)
		{
			// 뗌을 받지 못한 채 다시 눌렸다(멈춘 World 등). 이전 가져감을 끝낸다.
			if (mouseCaptures[*slot] != nullptr) { LoseMouseCapture(*slot); }
			if (!mouse.has_value()) { continue; }

			mouseCaptures[*slot] = RouteMouseButtonDown(keyEvent.key, ToVector2(*mouse));
			consumedThisFrame[*slot] = mouseCaptures[*slot] != nullptr;
		}
		else if (mouseCaptures[*slot] != nullptr)
		{
			// 콜백이 다시 이 층을 부르더라도 끝난 가져감이 남지 않게 먼저 비운다.
			Widget* owner = std::exchange(mouseCaptures[*slot], nullptr);
			if (ContainsWidget(owner))
			{
				// 위치를 모르면 클릭인지 판단할 수 없으므로 뗌 대신 가져감 끝으로 알린다.
				if (mouse.has_value()) { owner->OnMouseButtonUp(keyEvent.key, ToVector2(*mouse)); }
				else { owner->OnMouseCaptureLost(keyEvent.key); }
			}
			consumedThisFrame[*slot] = true;
		}
	}

	// 이번 프레임에 가져갔거나 아직 가지고 있는 버튼은 게임이 누름, 누르고 있음, 뗌을 모두 받지 않는다.
	for (std::size_t slot = 0; slot < MouseButtonCount; ++slot)
	{
		if (consumedThisFrame[slot] || mouseCaptures[slot] != nullptr) { input.ConsumeKey(ToMouseButtonKey(slot)); }
	}
}

void WidgetLayer::ReleaseMouseCapture()
{
	for (std::size_t slot = 0; slot < MouseButtonCount; ++slot)
	{
		if (mouseCaptures[slot] != nullptr) { LoseMouseCapture(slot); }
	}
}

Widget* WidgetLayer::RouteMouseButtonDown(Key button, const Vector2& point)
{
	for (std::size_t index = rootWidgets.size(); index > 0; --index)
	{
		Widget* hit = FindTopWidgetAt(*rootWidgets[index - 1], point);
		if (hit == nullptr) { continue; }

		// 맨 위 위젯부터 부모 쪽으로만 묻는다. 그 아래에 겹친 다른 위젯에는 넘기지 않는다.
		for (Widget* widget = hit; widget != nullptr; widget = widget->GetParent())
		{
			if (widget->OnMouseButtonDown(button, point)) { return widget; }
		}
		return nullptr;
	}
	return nullptr;
}

void WidgetLayer::LoseMouseCapture(std::size_t slot)
{
	Widget* owner = std::exchange(mouseCaptures[slot], nullptr);
	if (owner != nullptr && ContainsWidget(owner)) { owner->OnMouseCaptureLost(ToMouseButtonKey(slot)); }
}

bool WidgetLayer::ContainsWidget(const Widget* widget) const
{
	return std::any_of(rootWidgets.begin(), rootWidgets.end(),
		[widget](const std::unique_ptr<Widget>& rootWidget) { return IsInTree(*rootWidget, widget); });
}
