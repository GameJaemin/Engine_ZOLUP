#include "KeyBindingMenu.h"
#include "Input/InputState.h"
#include "PlayerUi.h"
bool HandleKeyBindingMenu(PlayerUi &ui, const InputState &input) {
  if (ui.screen != 3)
    return false;
  bool changed = false;
  for (const auto &event : input.GetFrameEvents()) {
    if (event.type != KeyEventType::Pressed)
      continue;
    const auto key = event.key;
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
    if (key == Key::Escape) {
      ui.screen = 1;
      ui.selected = 6;
      ui.bindingMessage.clear();
      return changed;
    }
    if (key == Key::Up || key == Key::W)
      ui.selected =
          (ui.selected + GameKeyBindings::Count) % (GameKeyBindings::Count + 1);
    if (key == Key::Down || key == Key::S)
      ui.selected = (ui.selected + 1) % (GameKeyBindings::Count + 1);
    if (key == Key::Enter || key == Key::T) {
      if (ui.selected == GameKeyBindings::Count) {
        ui.bindings = {};
        ui.bindingMessage = "기본 키로 초기화했습니다";
        changed = true;
      } else {
        ui.captureBinding = ui.selected;
        ui.bindingMessage = "사용할 키나 마우스 버튼을 누르세요 · Esc 취소";
      }
      return changed;
    }
  }
  return changed;
}
