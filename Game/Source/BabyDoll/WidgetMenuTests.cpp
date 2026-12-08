#include "ContentAuthoringTests.h"
#include "PlayerUi.h"
#include "UI/Geometry.h"
#include "UI/TextBlock.h"
#include "UI/WidgetLayer.h"
#include <functional>
void ContentAuthoringTests::CheckWidgetMenus(BabyDollApplication &a) {
  auto old = std::move(a.playerUi);
  bool paused = a.paused, captured = a.captured, esc = a.scenarioEscMenu;
  float time = a.levelScenario->time, sensitivity = a.config.mouseSensitivity;
  struct Restore {
    std::function<void()> f;
    ~Restore() { f(); }
  } restore{[&] {
    if (a.playerUi)
      a.playerUi->hud.Detach();
    a.playerUi = std::move(old);
    a.paused = paused;
    a.captured = captured;
    a.scenarioEscMenu = esc;
    a.levelScenario->time = time;
    a.config.mouseSensitivity = sensitivity;
  }};
  a.paused = true;
  a.captured = false;
  a.scenarioEscMenu = false;
  a.levelScenario->time = 0;
  InputState empty;
  a.HandleWidgetMenu(empty, .016f);
  auto &ui = *a.playerUi;
  auto press = [&](Key key) {
    InputState input;
    input.PressKey(key);
    a.HandleWidgetMenu(input, .016f);
  };
  ui.selected = a.HasSavedRun() ? 2 : 1;
  press(Key::Enter);
  Check(ui.screen == 1 && ui.selected == 0,
        "keyboard Enter opens the settings widget");
  press(Key::Down);
  Check(ui.selected == 1, "settings keyboard focus moves once per press");
  press(Key::Escape);
  Check(ui.screen == 0,
        "Escape returns from settings without starting the run");
  a.UpdateWidgetMenus(empty, .016f);
  Check(ui.title.view->GetText() == "BABY DOLL",
        "title uses retained widget text");
  TextBlock measure;
  measure.SetFont(ui.rows[0].view->GetFont());
  measure.SetFontSize(26);
  auto wrapped =
      BabyDoll::HudRoot::Wrap(measure, "한글 문장과 English words 12345", 160);
  Check(wrapped.find('\n') != std::string::npos &&
            wrapped.find("English") != std::string::npos,
        "widget wrapping preserves English words and wraps Korean");
  Check(BabyDoll::HudRoot::Typed("가나다", .1f, 15) == "가",
        "radio typing preserves UTF-8 character boundaries");
  a.paused = false;
  a.scenarioEscMenu = true;
  a.levelScenario->time = 20;
  press(Key::Escape);
  Check(!a.paused && !a.scenarioEscMenu,
        "Esc menu closes while the game remains running");
}
