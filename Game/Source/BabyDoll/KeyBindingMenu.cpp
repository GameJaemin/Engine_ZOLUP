#include "KeyBindingMenu.h"
#include "Input/InputState.h"
#include "PlayerUi.h"
#include "SettingsMenu.h"
#include <algorithm>
#include <array>
namespace KeyBindingLayout {
namespace {
constexpr std::array<int, GameKeyBindings::Count + 1> Order{
    GameKeyBindings::LeftFoot,  GameKeyBindings::CoopUse,
    GameKeyBindings::CoopRightFoot, GameKeyBindings::SoloRightFoot,
    GameKeyBindings::SoloUse,   GameKeyBindings::Forward,
    GameKeyBindings::Back,      GameKeyBindings::Left,
    GameKeyBindings::Right,     GameKeyBindings::Sprint,
    GameKeyBindings::Count};
} // namespace
int RowCount() { return int(Order.size()); }
int Action(int row) {
  return Order[std::clamp(row, 0, RowCount() - 1)];
}
int RowOf(int action) {
  return int(std::ranges::find(Order, action) - Order.begin());
}
Group GroupOf(int row) {
  return row < 2 ? P1 : row == 2 ? P2 : row < RowCount() - 1 ? Solo : Reset;
}
Vector2 GroupPosition(Group group) {
  return group == P1 ? Vector2{100, 380}
         : group == P2 ? Vector2{700, 380}
                       : Vector2{1300, 380};
}
Vector2 Position(int row) {
  const auto group = GroupOf(row);
  if (group == Reset)
    return {100, 660};
  const int first = group == P1 ? 0 : group == P2 ? 2 : 3;
  const auto origin = GroupPosition(group);
  return {origin.x, origin.y + 60 + (row - first) * RowStep};
}
int RowAt(Vector2 p) {
  for (int row = 0; row < RowCount(); ++row) {
    const auto at = Position(row);
    if (p.x >= at.x - 20 && p.x < at.x + RowWidth && p.y >= at.y - 8 &&
        p.y < at.y - 8 + RowStep)
      return row;
  }
  return -1;
}
} // namespace KeyBindingLayout
bool HandleKeyBindingMenu(PlayerUi &ui, const InputState &input,
                          std::optional<Vector2> cursor,
                          const std::function<int(Vector2)> &rowAt,
                          const std::function<bool(Vector2)> &closeAt) {
  if (ui.screen != 3)
    return false;
  bool changed = false;
  const int count = KeyBindingLayout::RowCount();
  const int hovered =
      cursor ? (rowAt ? rowAt(*cursor) : KeyBindingLayout::RowAt(*cursor)) : -1;
  const bool moved =
      cursor && (!ui.lastCursor || ui.lastCursor->x != cursor->x ||
                 ui.lastCursor->y != cursor->y);
  ui.lastCursor = cursor;
  if (ui.captureBinding < 0 && moved && hovered >= 0)
    ui.selected = hovered;
  for (const auto &event : input.GetFrameEvents()) {
    if (event.type != KeyEventType::Pressed)
      continue;
    auto key = event.key;
    if (ui.captureBinding >= 0) {
      if (key == Key::Escape) {
        ui.captureBinding = -1;
        ui.bindingMessage.clear();
        return changed;
      }
      if (!GameKeyBindings::Allowed(key)) {
        ui.bindingMessage = "Esc / Enter / Tab / Space는 공통 조작 키입니다";
        continue;
      }
      if (!ui.bindings.Assign(
              static_cast<GameKeyBindings::Action>(ui.captureBinding), key)) {
        ui.bindingMessage = "같은 조작 모드의 다른 동작과 겹치는 키입니다";
        continue;
      }
      ui.captureBinding = -1;
      ui.bindingMessage = "키를 변경했습니다";
      changed = true;
      return changed;
    }
    if (key == Key::MouseLeft && cursor && closeAt && closeAt(*cursor))
      key = Key::Escape;
    if (key == Key::Escape) {
      ui.screen = 1;
      ui.settingsTab = SettingsMenu::TabOf(SettingsMenu::Item::KeyMapping);
      ui.selected = SettingsMenu::RowOf(SettingsMenu::Item::KeyMapping);
      ui.bindingMessage.clear();
      return changed;
    }
    // 칸을 클릭하면 그 칸을 고르고 Enter와 같이 동작한다. 칸 밖 클릭은 무시한다.
    if (key == Key::MouseLeft) {
      if (hovered < 0)
        continue;
      ui.selected = hovered;
      key = Key::Enter;
    }
    if (key == Key::Up || key == Key::W)
      ui.selected = (ui.selected + count - 1) % count;
    if (key == Key::Down || key == Key::S)
      ui.selected = (ui.selected + 1) % count;
    if (key == Key::Enter || key == Key::T) {
      const int action = KeyBindingLayout::Action(ui.selected);
      if (action == GameKeyBindings::Count) {
        ui.bindings = {};
        ui.bindingMessage = "기본 키로 초기화했습니다";
        changed = true;
      } else {
        ui.captureBinding = action;
        ui.bindingMessage = "사용할 키나 마우스 버튼을 누르세요 · Esc 취소";
      }
      return changed;
    }
  }
  return changed;
}
