#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "ContentSceneState.h"
#include "Engine.h"
#include "GameObject.h"
#include "HudStyle.h"
#include "KeyBindingMenu.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "PoseAnimatorComponent.h"
#include "SettingsMenu.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
namespace {
// UI 기획서 v2 6장 시작 메뉴(끝내기), 24장 Esc 메뉴(메인으로 나가기).
std::vector<std::string> MenuRows(bool fresh, bool clear, bool saved) {
  if (clear)
    return {"다시 하기", "타이틀로"};
  if (fresh) {
    std::vector<std::string> r;
    if (saved)
      r.push_back("계속하기");
    r.push_back("게임 시작");
    // 저장된 진행(이 맵의 체크포인트)을 지운다. 계속하기가 기본 선택이라 지난
    // 판의 문·스티치 상태가 매번 돌아오는 것을 끊는다.
    if (saved)
      r.push_back("저장 지우기");
    r.insert(r.end(), {"설정", "끝내기"});
    return r;
  }
  return {"계속하기", "조작 가이드", "설정", "메인으로 나가기"};
}
// 시작 · Esc 메뉴 줄 배치(1920×1080).
constexpr float MenuRowX = 100, MenuRowY = 390, MenuRowStep = 64,
                MenuRowWidth = 640;
int MenuRowAt(Vector2 p, int count) {
  if (p.x < MenuRowX - 20 || p.x > MenuRowX + MenuRowWidth ||
      p.y < MenuRowY - 8)
    return -1;
  const int row = int((p.y - (MenuRowY - 8)) / MenuRowStep);
  return row < count ? row : -1;
}
// Viewport mouse position to the 1920x1080 menu artboard, through the menu
// root's layout of the last drawn frame (same as the mini game cursor).
std::optional<Vector2> MenuCursor(const InputState &input,
                                  const BabyDoll::HudRoot &root) {
  const auto p = input.GetMousePosition();
  if (!p)
    return std::nullopt;
  return root.ToCanvas({float(p->x), float(p->y)});
}
// 새 메뉴 화면(WidgetLogic/Menu)은 뷰포트 마우스 위치를 그대로 받아 위젯 배치로 칸을 찾는다.
std::optional<Vector2> ViewportCursor(const InputState &input) {
  const auto p = input.GetMousePosition();
  if (!p)
    return std::nullopt;
  return Vector2{float(p->x), float(p->y)};
}
} // namespace
// The clear screen's 다시 하기 / 타이틀로 open mapFirstLevel afresh. In editor
// Play a floor map stays on the map being tested; a map that holds both floors
// (Level_Main, whose firstLevel is itself) reopens in editor Play as well.
bool BabyDollApplication::CanReopenFirstLevel() const {
  return world && !mapFirstLevel.empty() &&
         (!world->IsPlayInEditor() || (MapHasChapter(1) && MapHasChapter(2)));
}
void BabyDollApplication::BeginWidgetRun(bool load) {
  auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
  const auto from = t->GetWorldTransform();
  const float fov = camera->GetVerticalFovDegrees();
  if (load && !LoadCheckpoint()) {
    toast = "저장된 진행을 불러오지 못했다";
    toastTime = 3;
    return;
  }
  if (!load) {
    ResetRun();
    // 새 게임에서만 초반 조작 안내를 띄운다(UI 기획서 v2 9장). 이어하기는
    // LoadCheckpoint → RestoreCheckpoint가 끈다.
    StartTutorialGuide();
  }
  auto &ui = *playerUi;
  ui.screen = ui.selected = 0;
  ui.transitionFrom = from;
  ui.fromFov = fov;
  ui.transitionDuration = levelScenario->Tune("titleCameraBlendSeconds", 1.8f);
  ui.transition = ui.transitionDuration;
  ResumeScenarioGuide();
  playerWakeRemaining =
      playerAnimator && playerCharacter.clips.contains("wake")
          ? playerAnimator->GetClipDuration(playerCharacter.Clip("wake"))
          : 0;
  wakeLockRemaining = (std::max)(playerWakeRemaining, ui.transitionDuration);
  // 시작 연출(시작 카메라 전환 + Wake_Up) 동안 HUD를 숨긴다(UI 기획서 v2 29장).
  // 조작 잠금이 풀리고 맵 수치 hudIntroDelay가 지나면 나타난다.
  cinematicHide.StartIntro();
  orbit->Reset(player->GetPosition() + Vector3{0, config.cameraAimHeight, 0},
               player->GetYaw(), config);
}
bool BabyDollApplication::HandleWidgetMenu(const InputState &input,
                                           float elapsed) {
  if (!levelScenario)
    return false;
  if (!playerUi) {
    playerUi = std::make_unique<PlayerUi>();
    playerUi->sensitivity = playerUi->defaultSensitivity =
        config.mouseSensitivity;
    playerUi->Load();
    SettingsMenu::ApplyDisplay(*playerUi, true);
    // Editor/test sessions keep their explicit input profile on initialization.
    // A floor change (arrivalPending) continues the run, so it keeps the
    // player's saved settings (Settings.json) instead of the map's profile.
    if (contentScene && contentScene->testing && !arrivalPending) {
      playerUi->soloControls = soloControls;
      playerUi->soloWasd = freeMove;
      playerUi->bindings = inputAdapter.keys;
    }
  }
  inputAdapter.keys = playerUi->bindings;
  if (arrivalPending) {
    // Loaded by a floor change (1F stairs -> B1F, or New Game -> 1F): start
    // the run at once. B1F arrives awake, without the title camera blend.
    arrivalPending = false;
    BeginWidgetRun(false);
    if (mapStartChapter == 2) {
      playerUi->transition = 0;
      playerWakeRemaining = wakeLockRemaining = 0;
      // 층 이동은 새 게임이 아니므로 초반 조작 안내를 다시 띄우지 않고,
      // 시작 연출이 없으므로 HUD도 숨기지 않는다.
      cinematicHide.StopIntro();
      tutorialGuide.Stop();
    }
    // Arrive where the level step asked (a marker or start in this map).
    if (const auto *spot = arrivalID.empty() ? nullptr : levelScenario->Find(arrivalID)) {
      player->Teleport(spot->transform.position);
      player->SetYaw(spot->transform.rotation.ToEulerAngles().yaw);
      orbit->Reset(player->GetPosition() + Vector3{0, config.cameraAimHeight, 0}, player->GetYaw(), config);
    }
    arrivalFade = ArrivalFadeSeconds;
    paused = false;
    SetCaptured(true);
    SaveCheckpoint(!world->IsPlayInEditor()); // the game saves the arrival; editor Play keeps it in memory
  }
  if (OnlineActive()) {
    soloControls = freeMove = false;
    return false;
  }
  auto &ui = *playerUi;
  soloControls = ui.soloControls;
  freeMove = soloControls && ui.soloWasd;
  rearCamEnabled = ui.rearCam; stitchRedLightEnabled = ui.stitchRedLight; smashShakeEnabled = ui.smashShake; playerFurEnabled = ui.playerFur; stitchFurEnabled = ui.stitchFur;
  config.mouseSensitivity = ui.sensitivity;
  config.invertMouseY = ui.invertY;
  if (auto *worldAudio = world ? world->GetAudioSystem() : nullptr)
    worldAudio->SetMasterVolume(ui.volume);
  audio.SetCategoryVolumes(ui.musicVolume, ui.effectsVolume);
  const bool fresh = StartScreenOpen(),
             clear = progress.stage == EscapeStage::Cleared;
  const bool menu = (paused || scenarioEscMenu || clear) && !captured &&
                    levelScenario->readID.empty();
  // 엑셀 M4: 타이틀 화면에서만 도는 메인 타이틀 음악.
  audio.UpdateInterfaceLoop("music_title", menu && fresh);
  if (!menu) {
    ui.context = -1;
    return false;
  }
  int context = fresh ? 0 : clear ? 2 : 1;
  if (ui.context != context) {
    ui.context = context;
    ui.screen = ui.selected = 0;
  }
  const auto rows = MenuRows(fresh, clear, HasSavedRun());
  // 새 메뉴 화면이 떠 있으면 그 화면의 지난 프레임 배치로, 아니면 옛 화면
  // 좌표(1920×1080)로 마우스 아래 칸을 찾는다. 고르고 바꾸는 규칙은 같다.
  const bool widgetMenu = menuScreens.Shown() != BabyDoll::WidgetLogic::MenuPage::None;
  const auto cursor = widgetMenu ? ViewportCursor(input) : MenuCursor(input, ui.hud);
  const auto menuRowAt = [&](Vector2 p, int count) {
    return widgetMenu ? menuScreens.MenuRowAt(p, count) : MenuRowAt(p, count);
  };
  const auto settingsTabAt = [&](Vector2 p) {
    return widgetMenu ? menuScreens.SettingsTabAt(p) : SettingsMenu::TabAt(p);
  };
  const auto settingsRowAt = [&](Vector2 p, int count) {
    return widgetMenu ? menuScreens.SettingsRowAt(p, count) : SettingsMenu::RowAt(p, count);
  };
  const auto settingsSliderAt = [&](Vector2 p, int row) {
    return widgetMenu ? menuScreens.SettingsSliderAt(p, row) : SettingsMenu::SliderAt(p, row);
  };
  if (ui.screen == 3) {
    std::function<int(Vector2)> keyRowAt;
    std::function<bool(Vector2)> closeAt;
    if (widgetMenu) {
      keyRowAt = [this](Vector2 p) {
        const int action = menuScreens.KeyActionAt(p);
        return action < 0 ? -1 : KeyBindingLayout::RowOf(action);
      };
      closeAt = [this](Vector2 p) { return menuScreens.CloseAt(p); };
    }
    if (HandleKeyBindingMenu(ui, input, cursor, keyRowAt, closeAt) && !ui.Save()) {
      toast = "설정을 저장하지 못했다";
      toastTime = 3;
    }
    inputAdapter.keys = ui.bindings;
    return true;
  }
  const bool moved = cursor && (!ui.lastCursor || ui.lastCursor->x != cursor->x ||
                                ui.lastCursor->y != cursor->y);
  ui.lastCursor = cursor;
  // 엑셀 U1·U2: 고른 줄이 바뀌면 이동음, 고르거나 화면이 바뀌면 조작음(딸깍 두 번).
  const int selectedBefore = ui.selected, screenBefore = ui.screen;
  bool confirmed = false;
  struct MenuSound {
    BabyDollApplication &app;
    const int &selected, &screen, selectedBefore, screenBefore;
    const bool &confirmed;
    ~MenuSound() {
      if (confirmed || screen != screenBefore) app.audio.PlayInterface("ui_select");
      else if (selected != selectedBefore) app.audio.PlayInterface("ui_move");
    }
  } menuSound{*this, ui.selected, ui.screen, selectedBefore, screenBefore, confirmed};
  // 바뀐 설정을 게임에 바로 반영하고 저장한다.
  const auto applySettings = [&] {
    soloControls = ui.soloControls;
    freeMove = soloControls && ui.soloWasd;
    rearCamEnabled = ui.rearCam; stitchRedLightEnabled = ui.stitchRedLight; smashShakeEnabled = ui.smashShake; playerFurEnabled = ui.playerFur; stitchFurEnabled = ui.stitchFur;
    config.mouseSensitivity = ui.sensitivity;
    config.invertMouseY = ui.invertY;
    if (auto *worldAudio = world ? world->GetAudioSystem() : nullptr)
      worldAudio->SetMasterVolume(ui.volume);
    audio.SetCategoryVolumes(ui.musicVolume, ui.effectsVolume);
    inputAdapter.keys = ui.bindings;
    SettingsMenu::ApplyDisplay(ui, false);
    if (!ui.Save()) {
      toast = "설정을 저장하지 못했다";
      toastTime = 3;
    }
  };
  const auto openSettings = [&] {
    ui.screen = 1;
    ui.selected = 1;
    ui.resetArmed = false;
    ui.settingsMessage.clear();
  };
  const auto leaveGuide = [&] {
    if (ui.guideFromSettings) {
      ui.screen = 1;
      ui.settingsTab = SettingsMenu::TabOf(SettingsMenu::Item::Guide);
      ui.selected = SettingsMenu::RowOf(SettingsMenu::Item::Guide);
    } else
      ui.screen = ui.selected = 0;
    ui.guideFromSettings = false;
  };
  // 설정 항목을 고른다(Enter · T · 클릭). sign은 ← → 방향이다.
  const auto useSetting = [&](SettingsMenu::Item item, int sign, bool confirm) {
    using SettingsMenu::Item;
    if (item != Item::ResetDefaults)
      ui.resetArmed = false;
    if (item == Item::KeyMapping) {
      if (confirm) {
        ui.screen = 3;
        ui.selected = 0;
        ui.captureBinding = -1;
        ui.bindingMessage.clear();
      }
      return;
    }
    if (item == Item::Guide) {
      if (confirm) {
        ui.screen = 2;
        ui.selected = 0;
        ui.guideFromSettings = true;
      }
      return;
    }
    if (item == Item::ResetDefaults) {
      if (!confirm)
        return;
      if (!ui.resetArmed) {
        ui.resetArmed = true;
        ui.settingsMessage =
            "한 번 더 누르면 설정을 기본값으로 되돌립니다 (플레이 모드는 유지)";
        return;
      }
      ui.resetArmed = false;
      SettingsMenu::ResetDefaults(ui);
      ui.settingsMessage = "설정을 기본값으로 되돌렸습니다";
      applySettings();
      return;
    }
    // 개발자 테스트용: 스티치에게 붙잡혀도 죽지 않는다. 저장하지 않으며 게임을 다시 켜면 꺼진다.
    if (item == Item::GodMode) {
      godMode = !godMode;
      toast = godMode ? "무적 모드 켜짐 · 붙잡혀도 죽지 않는다" : "무적 모드 꺼짐";
      toastTime = 2;
      return;
    }
    if (SettingsMenu::Step(ui, item, sign))
      applySettings();
  };
  if (ui.screen == 1) {
    const auto &items = SettingsMenu::Items(ui.settingsTab);
    const int hoveredTab = cursor ? settingsTabAt(*cursor) : -1;
    const int hoveredRow =
        cursor ? settingsRowAt(*cursor, int(items.size())) : -1;
    if (moved && hoveredRow >= 0 && ui.selected != hoveredRow + 1) {
      ui.selected = hoveredRow + 1;
      ui.resetArmed = false;
    }
    // 슬라이더는 누른 채 끌어서 값을 바꾼다.
    if (cursor && hoveredRow >= 0 && input.IsKeyDown(Key::MouseLeft) &&
        SettingsMenu::IsSlider(items[hoveredRow]))
      if (const auto t = settingsSliderAt(*cursor, hoveredRow)) {
        const float before = SettingsMenu::SliderValue(ui, items[hoveredRow]);
        SettingsMenu::SetSlider(ui, items[hoveredRow], *t);
        if (SettingsMenu::SliderValue(ui, items[hoveredRow]) != before)
          applySettings();
      }
  }
  const int count = ui.screen == 1
                        ? 1 + int(SettingsMenu::Items(ui.settingsTab).size())
                    : ui.screen == 2 ? 1
                                     : int(rows.size());
  const int hoveredMenu =
      ui.screen == 0 && cursor ? menuRowAt(*cursor, count) : -1;
  if (moved && hoveredMenu >= 0 && ui.selected != hoveredMenu) {
    ui.selected = hoveredMenu;
    ui.resetArmed = false;
  }
  for (const auto &e : input.GetFrameEvents())
    if (e.type == KeyEventType::Pressed) {
      auto key = e.key;
      // 새 메뉴 화면의 "Esc 닫기" 칸 클릭은 Esc와 같다.
      if (key == Key::MouseLeft && cursor && widgetMenu && menuScreens.CloseAt(*cursor))
        key = Key::Escape;
      if (key == Key::Escape) {
        if (ui.screen == 2)
          leaveGuide();
        else if (ui.screen) {
          ui.screen = ui.selected = 0;
          ui.resetArmed = false;
          ui.settingsMessage.clear();
        } else if (!fresh && !clear)
          ResumeScenarioGuide();
        continue;
      }
      // 메뉴에서는 마우스로 가리키고 클릭해 고른다(UI 기획서 v2 3장).
      if (key == Key::MouseLeft) {
        if (!cursor)
          continue;
        if (ui.screen == 0) {
          if (hoveredMenu < 0)
            continue;
          ui.selected = hoveredMenu;
          key = Key::Enter;
        } else if (ui.screen == 1) {
          const auto &items = SettingsMenu::Items(ui.settingsTab);
          if (const int tab = settingsTabAt(*cursor); tab >= 0) {
            ui.settingsTab = tab;
            ui.selected = 0;
            ui.resetArmed = false;
            ui.settingsMessage.clear();
            continue;
          }
          const int row = settingsRowAt(*cursor, int(items.size()));
          if (row < 0)
            continue;
          ui.selected = row + 1;
          // 슬라이더 칸 클릭은 위에서 값으로 바꿨다. 이름 쪽 클릭만 고른다.
          if (SettingsMenu::IsSlider(items[row]))
            continue;
          useSetting(items[row], 1, true);
          confirmed = true;
          continue;
        } else
          key = Key::Enter;
      }
      if (key == Key::Enter || key == Key::T || key == Key::Left || key == Key::Right)
        confirmed = confirmed || key == Key::Enter || key == Key::T || ui.screen == 1;
      if (key == Key::Up || key == Key::W)
        ui.selected = (ui.selected + count - 1) % count;
      if (key == Key::Down || key == Key::S)
        ui.selected = (ui.selected + 1) % count;
      if (key == Key::Up || key == Key::W || key == Key::Down ||
          key == Key::S)
        ui.resetArmed = false;
      if (ui.screen == 1 && (key == Key::Left || key == Key::Right ||
                             key == Key::T || key == Key::Enter)) {
        const int sign = key == Key::Left ? -1 : 1;
        const bool confirm = key == Key::Enter || key == Key::T;
        if (ui.selected == 0) {
          // 탭 줄: ← → 로 탭을 바꾼다.
          if (!confirm) {
            ui.settingsTab =
                (ui.settingsTab + SettingsMenu::TabCount + sign) %
                SettingsMenu::TabCount;
            ui.settingsMessage.clear();
          }
          continue;
        }
        if (const auto item = SettingsMenu::Selected(ui))
          useSetting(*item, sign, confirm);
      } else if (key == Key::Enter || key == Key::T) {
        if (ui.screen == 2) {
          leaveGuide();
          continue;
        }
        if (ui.screen)
          continue;
        const auto action = rows[ui.selected];
        if (action == "설정") {
          ui.settingsTab = 0;
          openSettings();
        } else if (action == "조작 가이드") {
          ui.screen = 2;
          ui.selected = 0;
          ui.guideFromSettings = false;
        } else if (action == "게임 시작" || action == "다시 하기") {
          // A later floor map in the game launcher: a new game starts on 1F.
          // Level_Main (both floors in one map) reopens itself, editor Play too.
          if (CanReopenFirstLevel())
            RequestLevel(mapFirstLevel, {});
          else
            BeginWidgetRun(false);
        }
        else if (action == "저장 지우기") {
          // 한 번 더 눌러야 지운다(설정의 기본값 되돌리기와 같다).
          if (!ui.resetArmed) {
            ui.resetArmed = true;
            continue;
          }
          ui.resetArmed = false;
          ClearCheckpointFile();
          savedRunCleared = true;
          ui.selected = 0;
          toast = "저장된 진행을 지웠다";
          toastTime = 2;
        }
        else if (action == "계속하기") {
          if (fresh)
            BeginWidgetRun(true);
          else
            ResumeScenarioGuide();
        } else if (action == "타이틀로" && CanReopenFirstLevel()) {
          // After the last floor: back to the first floor's title screen.
          RequestLevel(mapFirstLevel, OpenAtTitle);
        } else if (action == "타이틀로" || action == "메인으로 나가기") {
          ResetRun(false);
          paused = true;
          scenarioEscMenu = false;
          SetCaptured(false);
          ui.screen = ui.selected = 0;
        } else if (world)
          world->RequestQuitGame(); // standalone: the program ends; editor Play: Play stops
      }
    }
  return true;
}
void BabyDollApplication::UpdateWidgetMenus(const InputState &input,
                                            float elapsed) {
  if (!playerUi || !levelScenario || OnlineActive()) {
    // LAN 중에는 위젯 메뉴를 그리지 않는다.
    menuScreens.Hide();
    return;
  }
  auto &ui = *playerUi;
  using namespace BabyDollHudStyle;
  ui.hud.Attach(GetWidgetWorld());
  const bool fresh = StartScreenOpen(),
             clear = progress.stage == EscapeStage::Cleared;
  const bool menu = (paused || scenarioEscMenu || clear) && !captured &&
                    levelScenario->readID.empty();
  const float fade =
      menu ? 1.f
           : std::clamp((ui.transition - (ui.transitionDuration - .3f)) / .3f,
                        0.f, 1.f);
  ui.hud.Fade(
      0); // reset retained widgets; Set below writes this frame's opacity.
  // 새 메뉴 화면(WidgetLogic/Menu)이 그렸으면 아래 옛 화면은 건너뛴다.
  const bool widgetScreens =
      UpdateMenuScreens(input, menu, fade, MenuRows(fresh, clear, HasSavedRun()));
  if (!widgetScreens && (menu || fade > 0)) {
    ui.hud.SetFill(ui.shade, TitleShade(), fade);
    ui.title.view->SetFont(AssetManager::Get().LoadFont(
        fresh && ui.screen == 0 ? TitleFont() : BodyFont()));
    ui.title.view->SetFontSize(fresh && ui.screen == 0 ? 108.f : Large);
    ui.hud.Set(ui.title,
               ui.screen == 3            ? "키 매핑"
               : fresh && ui.screen == 0 ? "BABY DOLL"
               : clear                   ? "탈출 성공"
               : ui.screen == 1          ? "설정"
               : ui.screen == 2          ? "조작 가이드"
                                         : "메뉴",
               {96, 185}, {}, {}, fade);
    auto rows = MenuRows(fresh, clear, HasSavedRun());
    if (ui.screen == 1) {
      // UI 기획서 v2 24장: 탭 줄 아래에 지금 탭의 항목. 이름은 왼쪽, 값은 ValueX 칸.
      using namespace SettingsMenu;
      for (int tab = 0; tab < TabCount; ++tab) {
        const bool active = tab == ui.settingsTab;
        ui.hud.Set(ui.tabs[tab], TabName(tab), {TabX + tab * TabStep, TabY}, {},
                   {}, fade * (active ? 1.f : .45f), active ? White : Gray);
      }
      ui.hud.Set(ui.tabLine, "", {TabX + ui.settingsTab * TabStep, TabY + 42},
                 {TabWidth - 50, 3}, {}, fade * (ui.selected == 0 ? 1.f : .55f),
                 ui.selected == 0 ? Common : White);
      const auto &items = Items(ui.settingsTab);
      // 슬라이더 그림 칸은 이 탭에서 몇 번째 슬라이더인지로 고른다. 탭마다 sliderTracks 개수까지 둘 수 있다.
      std::size_t sliderSlot = 0;
      for (size_t i = 0; i < items.size() && i < ui.rows.size(); ++i) {
        const bool chosen = int(i) + 1 == ui.selected;
        const float y = RowY + float(i) * RowStep, alpha = fade * (chosen ? 1.f : .52f);
        ui.hud.Set(ui.rows[i], (chosen ? "›  " : "    ") + Label(items[i]),
                   {RowX, y}, {}, {}, alpha);
        std::string value = Value(ui, items[i], godMode, inputAdapter.keys.Feet(true));
        float valueX = ValueX;
        if (IsSlider(items[i]) && sliderSlot < ui.sliderTracks.size()) {
          const float t = SliderValue(ui, items[i]);
          valueX = ValueX + SliderWidth + 32;
          const std::size_t slot = sliderSlot++;
          ui.hud.Set(ui.sliderTracks[slot], SliderTrack(), {ValueX, y + 22},
                     {SliderWidth, 8}, {}, fade * .55f);
          ui.hud.Set(ui.sliderHandles[slot], SliderHandle(),
                     {ValueX + t * (SliderWidth - 16), y + 12}, {16, 28}, {},
                     fade * (chosen ? 1.f : .5f));
        }
        if (items[i] == Item::ResetDefaults && ui.resetArmed)
          value = "한 번 더 누르면 되돌림";
        ui.hud.Set(ui.values[i], value, {valueX, y}, {}, {}, alpha,
                   items[i] == Item::ResetDefaults ? Red : White);
      }
      rows.clear();
    }
    if (ui.screen == 2) {
      const std::string movement =
          soloControls && freeMove
              ? inputAdapter.keys.Movement()
              : inputAdapter.keys.Feet(soloControls) + " : 양발 번갈아 걷기";
      const std::string use =
          GameKeyBindings::Name(inputAdapter.Use(soloControls));
      rows = {movement + "\n마우스 : 시야 돌리기" +
              (ui.invertY ? " (상하 반전)" : "") + "\n" + use +
              " : 상호작용 / 아이템 내려놓기\n테이블에서 " + use +
              " 누르고 있기 : 숨기 (떼면 나옴)\nEsc : 메뉴 / 열린 화면 닫기"};
    }
    if (ui.screen == 3) {
      // UI 기획서 v2 25장: P1 파랑 · P2 핑크로 묶는다. 솔로 키는 오른쪽에 따로 묶는다.
      using KeyBindingLayout::Group;
      const std::array<std::pair<Group, const char *>, 3> titles{{
          {Group::P1, "P1 · 테디 (파랑)"},
          {Group::P2, "P2 · 웬디 (핑크)"},
          {Group::Solo, "혼자 할 때 (솔로) · 왼발은 P1과 같음"}}};
      for (int g = 0; g < 3; ++g)
        ui.hud.Set(ui.groups[g], titles[g].second,
                   KeyBindingLayout::GroupPosition(titles[g].first), {}, {}, fade,
                   g == 0 ? P1 : g == 1 ? P2 : Gray);
      // P2 카메라는 마우스로 고정이라 고를 수 없는 줄로만 보여 준다.
      Vector2 camera = KeyBindingLayout::GroupPosition(Group::P2);
      camera.y += 60 + KeyBindingLayout::RowStep;
      ui.hud.Set(ui.groups[3], "    카메라   마우스 (바꿀 수 없음)", camera, {}, {},
                 fade * .4f);
      for (int row = 0; row < KeyBindingLayout::RowCount() && row < int(ui.rows.size());
           ++row) {
        const int action = KeyBindingLayout::Action(row);
        const auto group = KeyBindingLayout::GroupOf(row);
        const bool chosen = row == ui.selected;
        std::string label = GameKeyBindings::ActionName(action);
        if (action < GameKeyBindings::Count)
          label += "   " + (ui.captureBinding == action
                                ? std::string("[ 키를 누르세요 ]")
                                : GameKeyBindings::Name(ui.bindings.values[action]));
        ui.hud.Set(ui.rows[row], (chosen ? "›  " : "    ") + label,
                   KeyBindingLayout::Position(row), {}, {},
                   fade * (chosen ? 1.f : .6f),
                   group == Group::P1   ? P1
                   : group == Group::P2 ? P2
                                        : White);
      }
      rows.clear();
    }
    for (size_t i = 0; i < rows.size() && i < ui.rows.size(); ++i)
      ui.hud.Set(ui.rows[i],
                 (ui.screen != 2 && int(i) == ui.selected ? "›  " : "    ") +
                     (ui.screen == 0 && ui.resetArmed && rows[i] == "저장 지우기"
                          ? std::string("저장 지우기 · 한 번 더 누르면 지웁니다")
                          : rows[i]),
                 {MenuRowX, MenuRowY + float(i) * MenuRowStep}, {}, {},
                 fade * (int(i) == ui.selected ? 1.f : .52f));
    std::string notice =
        scenarioEscMenu ? "일시정지되지 않음 · 게임이 계속 진행 중" : "";
    if (fresh)
      notice = std::string(soloControls ? "솔로 · " : "협동 · ") +
               (soloControls && freeMove
                    ? inputAdapter.keys.Movement()
                    : inputAdapter.keys.Feet(soloControls) + " 교대 이동") +
               " · " + GameKeyBindings::Name(inputAdapter.Use(soloControls)) +
               " 상호작용";
    if (ui.screen == 1 && !ui.settingsMessage.empty())
      notice = ui.settingsMessage;
    if (ui.screen == 3)
      notice = ui.bindingMessage.empty()
                   ? "칸 클릭 또는 Enter → 사용할 키 입력 · 같은 조작 모드 안에서는 "
                     "한 키를 두 동작에 쓸 수 없습니다"
                   : ui.bindingMessage;
    if (clear) {
      char b[120];
      std::snprintf(b, sizeof(b), "클리어 시간 %02d:%02d · 잡힌 횟수 %d",
                    int(clearTime) / 60, int(clearTime) % 60, deaths);
      notice = b;
    }
    if (toastTime > 0)
      notice = toast;
    // 설정 · 키 매핑은 탭과 묶음 제목이 320 근처에 있어 안내를 제목 바로 아래에 둔다.
    ui.hud.Set(ui.notice, notice,
               {100, ui.screen == 1 || ui.screen == 3 ? 245.f : 320.f}, {}, {},
               fade, Gray);
    ui.hud.Set(
        ui.hint,
        ui.screen == 3 ? "클릭 · ↑ ↓ 선택     Enter 변경     Esc 돌아가기\nEsc / Enter / "
                         "Tab / Space는 공통 조작 키로 유지됩니다"
        : ui.screen == 1
            ? (ui.selected == 0
                   ? "← → 탭 바꾸기     ↓ 항목으로     클릭으로도 고를 수 있습니다     Esc 돌아가기"
                   : "← → 값 변경     Enter 결정     ↑ 맨 위에서 탭으로     Esc 돌아가기") +
                  std::string(ui.settingsTab == 1
                                  ? "\n해상도는 게임 화면 기준 · 창보다 크면 화면에 맞춤"
                                  : "")
            : "클릭 또는 ↑ ↓ · W / S 선택     Enter · T 결정     Esc 돌아가기",
        {96, 840}, {}, {}, fade * .65f);
    const std::array<Key, 6> keys{
        soloControls && freeMove ? inputAdapter.keys[GameKeyBindings::Forward]
                                 : inputAdapter.keys[GameKeyBindings::LeftFoot],
        inputAdapter.keys.RightFoot(soloControls),
        inputAdapter.Use(soloControls),
        Key::MouseMiddle,
        Key::Escape,
        ui.screen == 2 ? Key::W : Key::Enter};
    for (int i = 0; i < 6; ++i) {
      const std::string icon = i==3 ? MouseLookImage() : KeyImage(keys[i]);
      ui.hud.Set(ui.keys[i], icon, {96.f + i * 74, 920}, {52, 52},
                 {},
                 (fresh || ui.screen == 2 ? fade : 0.f) *
                     (input.IsKeyDown(keys[i]) ? 1.f : .45f),
                 i == 0   ? P1
                 : i == 1 ? P2
                          : Common);
      ui.hud.Set(ui.keyLabels[i], GameKeyBindings::Name(keys[i]),
                 {122.f + i * 74, 932}, {}, {.5f, 0},
                 icon.empty() && (fresh || ui.screen == 2) ? fade
                                                                        : 0.f);
    }
  }
  if (ui.transition > 0) {
    auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
    const auto end = t->GetWorldTransform();
    ui.transition = (std::max)(0.f, ui.transition - elapsed);
    float k = 1 - ui.transition / (std::max)(ui.transitionDuration, .01f);
    float power = levelScenario->Tune("titleCameraEasePower", 2.f);
    k = k < .5f ? .5f * std::pow(k * 2, power)
                : 1 - .5f * std::pow((1 - k) * 2, power);
    Vector3 p = Vector3::Lerp(ui.transitionFrom.position, end.position, k);
    const Vector3 aim = player->GetPosition() +
                        Vector3{0, config.cameraAimHeight, 0},
                  ray = p - aim;
    const float length = ray.Length();
    if (length > 1) {
      float safe = space.CameraDistance(aim, ray / length, length,
                                        config.cameraCollisionRadius);
      if (safe > 30)
        p = aim + ray * (safe / length);
    }
    t->SetPosition(p);
    camera->SetVerticalFovDegrees(
        ui.fromFov + (camera->GetVerticalFovDegrees() - ui.fromFov) * k);
    // Preserve both shots' framing, including shoulder offset and pitch.
    // Looking at the player here snaps away from the title's facing at entry
    // and away from the orbit camera's facing again when the blend finishes.
    (void)t->SetRotationQuaternion(
        Quaternion::Slerp(ui.transitionFrom.rotation, end.rotation, k));
  }
  if (fresh) {
    auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
    bool placed = false;
    // A placed Title Camera (Kit/Title Camera) frames the title; its scale is
    // ignored so resizing the gizmo never distorts the view.
    for (const auto &item : contentScene->document.items)
      if (item.enabled && item.role == "titleCamera") {
        t->SetPosition(item.transform.position);
        (void)t->SetRotationQuaternion(item.transform.rotation);
        placed = true;
        break;
      }
    if (!placed) {
      const Vector3 aim = player->GetPosition() + Vector3{0, 80, 0};
      Vector3 direction = PrototypeMath::Direction(player->GetYaw());
      Vector3 offset = direction * config.cameraDistance + Vector3{0, 170, 0};
      const float length = offset.Length();
      float safe = space.CameraDistance(aim, offset / length, length,
                                        config.cameraCollisionRadius);
      Vector3 p = aim + offset * ((std::max)(safe, 120.f) / length);
      t->SetPosition(p);
      Vector3 right{-direction.z, 0, direction.x};
      Vector3 d = aim - right * config.cameraDistance * .28f - p;
      t->SetRotation({std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
                      std::atan2(d.x, d.z) * 57.2957795f, 0});
    }
  }
}
