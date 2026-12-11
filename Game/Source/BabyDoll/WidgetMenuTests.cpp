#include "ContentAuthoringTests.h"
#include "HudStyle.h"
#include "InteractionPromptUi.h"
#include "KeyBindingMenu.h"
#include "PlayerUi.h"
#include "SettingsMenu.h"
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
  using SettingsMenu::Item;
  Check(ui.screen == 1 && ui.settingsTab == 0 &&
            SettingsMenu::Selected(ui) == Item::KeyMapping,
        "keyboard Enter opens the settings widget on the controls tab");
  press(Key::Down);
  Check(SettingsMenu::Selected(ui) == Item::Sensitivity,
        "settings keyboard focus moves once per press");
  press(Key::Up);
  press(Key::Up);
  Check(ui.selected == 0, "Up from the first setting reaches the tab bar");
  press(Key::Right);
  Check(ui.settingsTab == 1 && ui.selected == 0,
        "Right on the tab bar opens the next settings tab");
  press(Key::Left);
  press(Key::Left);
  Check(ui.settingsTab == 3, "settings tabs wrap from controls to game");
  Check(SettingsMenu::Items(0).size() >= 6 &&
            SettingsMenu::TabOf(Item::Volume) == 2 &&
            SettingsMenu::TabOf(Item::Resolution) == 1 &&
            SettingsMenu::TabOf(Item::GodMode) == 3 &&
            SettingsMenu::TabOf(Item::RearCam) == 1,
        "every existing setting keeps a place in the settings tabs");
  ui.settingsTab = 0;
  ui.selected = SettingsMenu::RowOf(Item::InvertY);
  ui.invertY = false;
  press(Key::Right);
  Check(ui.invertY && a.config.invertMouseY,
        "mouse vertical inversion applies to the live camera config");
  ui.selected = SettingsMenu::RowOf(Item::FootHint);
  press(Key::Enter);
  {
    PlayerUi saved;
    saved.settingsPath = ui.settingsPath;
    saved.Load();
    Check(saved.invertY && !saved.footHint,
          "vertical inversion and foot turn hint persist in settings");
  }
  // Stitch's red lights: off by default, one mouse click on the row turns them on.
  Check(!PlayerUi{}.stitchRedLight && SettingsMenu::TabOf(Item::StitchRedLight) == 1,
        "the Stitch red light setting sits in the screen tab and starts off");
  if (const auto *viewport = a.HudViewport()) {
    const float scale = (std::min)(viewport->WorkSize.x / 1920.f, viewport->WorkSize.y / 1080.f);
    auto clickRow = [&](Item item) {
      const float x = SettingsMenu::RowX + 40,
                  y = SettingsMenu::RowY + (SettingsMenu::RowOf(item) - 1) * SettingsMenu::RowStep + 16;
      InputState input;
      input.RecordMousePosition(int(viewport->WorkPos.x + x * scale), int(viewport->WorkPos.y + y * scale));
      input.PressKey(Key::MouseLeft);
      a.HandleWidgetMenu(input, .016f);
    };
    const int tabBefore = ui.settingsTab, selectedBefore = ui.selected;
    ui.settingsTab = SettingsMenu::TabOf(Item::StitchRedLight);
    ui.stitchRedLight = false;
    a.stitchRedLightEnabled = false;
    clickRow(Item::StitchRedLight);
    const bool onByClick = ui.stitchRedLight && a.stitchRedLightEnabled;
    PlayerUi saved;
    saved.settingsPath = ui.settingsPath;
    saved.Load();
    clickRow(Item::StitchRedLight);
    Check(onByClick && saved.stitchRedLight && !ui.stitchRedLight && !a.stitchRedLightEnabled,
          "one click on the Stitch red light row turns it on (saved and live), a second click turns it off");
    // The smash shake: on by default, one click turns it off and Stitch's
    // strikes no longer shake the camera; a second click turns it back on.
    Check(PlayerUi{}.smashShake && SettingsMenu::TabOf(Item::SmashShake) == 1,
          "the smash shake setting sits in the screen tab and starts on");
    ui.settingsTab = SettingsMenu::TabOf(Item::SmashShake);
    ui.smashShake = true;
    a.smashShakeEnabled = true;
    clickRow(Item::SmashShake);
    a.impactShakeTime = 0;
    a.StitchImpactShake(a.player->GetPosition());
    const bool offStill = !ui.smashShake && !a.smashShakeEnabled && a.impactShakeTime == 0;
    PlayerUi shakeSaved;
    shakeSaved.settingsPath = ui.settingsPath;
    shakeSaved.Load();
    clickRow(Item::SmashShake);
    a.StitchImpactShake(a.player->GetPosition());
    const bool onShakes = ui.smashShake && a.smashShakeEnabled && a.impactShakeTime > 0;
    a.impactShakeTime = 0;
    Check(offStill && !shakeSaved.smashShake && onShakes,
          "one click on the smash shake row turns it off (saved, no shake), a second click turns it back on");
    ui.settingsTab = tabBefore;
    ui.selected = selectedBefore;
  }
  ui.selected = SettingsMenu::RowOf(Item::Guide);
  press(Key::Enter);
  Check(ui.screen == 2, "settings reopens the control guide");
  press(Key::Escape);
  Check(ui.screen == 1 && SettingsMenu::Selected(ui) == Item::Guide,
        "closing the guide returns to the settings row that opened it");
  ui.selected = SettingsMenu::RowOf(Item::ResetDefaults);
  press(Key::Enter);
  Check(ui.invertY && ui.resetArmed,
        "restoring defaults asks for a second press first");
  press(Key::Enter);
  Check(!ui.invertY && ui.footHint && !a.config.invertMouseY &&
            !ui.resetArmed,
        "restoring defaults resets the controls settings");
  ui.selected = SettingsMenu::RowOf(Item::PlayMode);
  ui.soloControls = false;
  ui.soloWasd = false;
  press(Key::Right);
  Check(a.soloControls && !a.freeMove,
        "settings restores solo S/D alternating control mode");
  ui.selected = SettingsMenu::RowOf(Item::SoloMove);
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
  ui.selected = SettingsMenu::RowOf(Item::PlayMode);
  press(Key::Left);
  Check(!a.soloControls && !a.freeMove,
        "co-op mode never keeps WASD movement enabled");
  ui.settingsTab = SettingsMenu::TabOf(Item::Resolution);
  ui.selected = SettingsMenu::RowOf(Item::Resolution);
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
  ui.settingsTab = 0;
  ui.selected = 0;
  press(Key::Down);
  Check(ui.resolution == 0 && SettingsMenu::Selected(ui) == Item::KeyMapping,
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
  ui.selected = KeyBindingLayout::RowOf(GameKeyBindings::CoopRightFoot);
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
  ui.selected = KeyBindingLayout::RowOf(GameKeyBindings::SoloUse);
  press(Key::Enter);
  press(Key::F);
  InputState use;
  use.PressKey(Key::F);
  Check(a.inputAdapter.Read(use, true).command.interact &&
            a.inputAdapter.Read(use, true).command.interactHeld,
        "rebound solo interaction supports press and hold");
  ui.selected = KeyBindingLayout::RowOf(GameKeyBindings::Forward);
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
  ui.selected = KeyBindingLayout::RowOf(GameKeyBindings::Count);
  press(Key::Enter);
  Check(ui.bindings.values == GameKeyBindings{}.values,
        "key settings can restore every default binding");
  press(Key::Escape);
  Check(ui.screen == 1 && SettingsMenu::Selected(ui) == Item::KeyMapping,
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
