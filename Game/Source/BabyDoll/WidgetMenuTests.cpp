#include "ContentAuthoringTests.h"
#include "HudStyle.h"
#include "InteractionPromptUi.h"
#include "KeyBindingMenu.h"
#include "PlayerUi.h"
#include "UI/Geometry.h"
#include "UI/TextBlock.h"
#include "UI/WidgetLayer.h"
#include <functional>
void ContentAuthoringTests::CheckWidgetMenus(BabyDollApplication &a) {
  {
    PlayerUi local;
    local.screen = 3;
    InputState buffered;
    buffered.PressKey(Key::Escape);
    buffered.PressKey(Key::Enter);
    buffered.PressKey(Key::K);
    HandleKeyBindingMenu(local, buffered);
    Check(local.screen == 1 && local.captureBinding < 0 &&
              local.bindings.values == GameKeyBindings{}.values,
          "leaving key settings discards buffered events for the old screen");
    local.screen = 3;
    local.captureBinding = 0;
    HandleKeyBindingMenu(local, buffered);
    Check(local.screen == 3 && local.captureBinding < 0 &&
              local.bindings.values == GameKeyBindings{}.values,
          "canceling key capture cannot restart capture from buffered events");
    local.selected = 0;
    InputState enterAndKey;
    enterAndKey.PressKey(Key::Enter);
    enterAndKey.PressKey(Key::K);
    HandleKeyBindingMenu(local, enterAndKey);
    Check(local.captureBinding == 0 &&
              local.bindings.values == GameKeyBindings{}.values,
          "starting capture waits for a fresh input event");
    Check(BabyDollHudStyle::KeyImage(Key::MouseMiddle).empty() &&
              std::string(BabyDollHudStyle::MouseLookImage())
                      .find("mouse_move") != std::string::npos &&
              InteractionPromptUi::LineText(Key::MouseMiddle, "들기")
                      .find("휠 클릭") != std::string::npos,
          "wheel click uses explicit text while camera movement keeps its own "
          "icon");
  }
  auto old = std::move(a.playerUi);
  bool paused = a.paused, captured = a.captured, esc = a.scenarioEscMenu;
  const bool solo = a.soloControls, free = a.freeMove;
  const auto bindings = a.inputAdapter.keys;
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
    a.soloControls = solo;
    a.freeMove = free;
    a.inputAdapter.keys = bindings;
  }};
  a.paused = true;
  a.captured = false;
  a.scenarioEscMenu = false;
  a.levelScenario->time = 0;
  InputState empty;
  a.HandleWidgetMenu(empty, .016f);
  auto &ui = *a.playerUi;
  ui.settingsPath = "Intermediate/BabyDoll/Tests/SoloSettings.json";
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
  ui.selected = 3;
  ui.soloControls = false;
  ui.soloWasd = false;
  press(Key::Right);
  Check(a.soloControls && !a.freeMove,
        "settings restores solo S/D alternating control mode");
  ui.selected = 4;
  press(Key::Right);
  Check(a.soloControls && a.freeMove, "solo movement can switch to WASD");
  const float titleTime = a.levelScenario->time;
  a.levelScenario->time = 20;
  a.UpdateWidgetHud(.2f);
  Check(ui.game.movement.view->GetText() == "WASD 이동 · Shift 달리기",
        "WASD HUD shows directional controls instead of alternating feet");
  a.levelScenario->time = titleTime;
  PlayerUi restored;
  restored.settingsPath = ui.settingsPath;
  restored.Load();
  Check(restored.soloControls && restored.soloWasd,
        "solo movement preference persists in settings");
  press(Key::Left);
  Check(a.soloControls && !a.freeMove, "solo movement can return to S/D");
  ui.selected = 3;
  press(Key::Left);
  Check(!a.soloControls && !a.freeMove,
        "co-op mode never keeps WASD movement enabled");
  ui.selected = 5;
  ui.resolution = 0;
  press(Key::Right);
  Check(ui.resolution == 1, "settings selects a physical 1280x720 Game view");
  PlayerUi resolutionRestored;
  resolutionRestored.settingsPath = ui.settingsPath;
  resolutionRestored.Load();
  Check(resolutionRestored.resolution == 1,
        "selected Game view resolution persists across sessions");
  press(Key::Left);
  Check(ui.resolution == 0, "resolution can return to automatic native sizing");
  press(Key::Left);
  Check(ui.resolution == 4, "resolution choices wrap from Auto to 3840x2160");
  press(Key::Right);
  press(Key::Down);
  Check(ui.resolution == 0 && ui.selected == 6,
        "settings navigation reaches the key binding submenu");
  press(Key::Enter);
  Check(ui.screen == 3, "Enter opens key binding settings");
  Check(!GameKeyBindings{}.Assign(GameKeyBindings::CoopUse, Key::W),
        "interaction binding cannot steal a direction key used while hiding");
  press(Key::Enter);
  press(Key::Space);
  Check(ui.captureBinding == 0 &&
            ui.bindings[GameKeyBindings::LeftFoot] == Key::S,
        "reserved skip key is rejected without changing the binding");
  press(Key::K);
  Check(ui.captureBinding < 0 &&
            a.inputAdapter.keys[GameKeyBindings::LeftFoot] == Key::K,
        "capturing a new key updates the live input adapter");
  ui.selected = 1;
  press(Key::Enter);
  press(Key::K);
  Check(ui.captureBinding == 1 &&
            ui.bindings[GameKeyBindings::CoopRightFoot] == Key::Period,
        "conflicting foot keys are rejected without losing the old binding");
  press(Key::L);
  PlayerUi rebound;
  rebound.settingsPath = ui.settingsPath;
  rebound.Load();
  Check(rebound.bindings[GameKeyBindings::LeftFoot] == Key::K &&
            rebound.bindings[GameKeyBindings::CoopRightFoot] == Key::L,
        "custom key bindings survive settings reload");
  InputState custom;
  custom.PressKey(Key::K);
  custom.PressKey(Key::L);
  Check(a.inputAdapter.Read(custom).command.feet == std::vector<int>({0, 1}),
        "rebound feet emit the expected ordered gameplay steps");
  ui.selected = GameKeyBindings::SoloUse;
  press(Key::Enter);
  press(Key::F);
  InputState use;
  use.PressKey(Key::F);
  Check(a.inputAdapter.Read(use, true).command.interact &&
            a.inputAdapter.Read(use, true).command.interactHeld,
        "rebound solo interaction supports press and hold");
  ui.selected = GameKeyBindings::Forward;
  press(Key::Enter);
  press(Key::I);
  InputState move;
  move.PressKey(Key::I);
  Check(a.inputAdapter.Read(move, true, true).command.forward == 1 &&
            a.inputAdapter.Read(move, true, true).command.feet.empty(),
        "custom directional movement remains separate from alternating foot "
        "controls");
  ui.selected = 0;
  press(Key::Enter);
  press(Key::Escape);
  Check(ui.screen == 3 && ui.captureBinding < 0,
        "Escape cancels key capture without leaving settings");
  ui.selected = GameKeyBindings::Count;
  press(Key::Enter);
  Check(ui.bindings.values == GameKeyBindings{}.values,
        "key settings can restore every default binding");
  press(Key::Escape);
  Check(ui.screen == 1 && ui.selected == 6,
        "key settings returns to the settings submenu");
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
