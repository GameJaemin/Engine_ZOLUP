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
#include "TraversalComponent.h"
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
// 메뉴 화면(WidgetLogic/Menu)은 뷰포트 마우스 위치를 그대로 받아 위젯 배치로 칸을 찾는다.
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
  if (load && !LoadCheckpoint(CheckpointPath())) {
    toast = "저장된 진행을 불러오지 못했다";
    toastTime = 3;
    return;
  }
  if (!load && runUntouched) {
    // The map was just opened and nothing ran: it is already a new game.
    // Only the save is cleared, as ResetRun would.
    ClearCheckpointFile();
    StartTutorialGuide();
  } else if (!load) {
    ResetRun();
    // 새 게임에서만 초반 조작 안내를 띄운다(UI 기획서 v2 9장). 이어하기는
    // LoadCheckpoint → RestoreCheckpoint가 끈다.
    StartTutorialGuide();
  }
  runUntouched = false;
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
void BabyDollApplication::PlacePlayerAt(const ContentItem &spot) {
  // 숨기와 오르내리기 상태를 먼저 풀어야 새 위치에서 바로 걸을 수 있다.
  if (occupiedTable >= 0) {
    tables[occupiedTable]->Leave();
    occupiedTable = -1;
  }
  // Reset은 스태미나도 채우므로 오르내리는 중일 때만 부른다.
  if (traversal->IsActive()) {
    traversal->Reset(config.hangDuration);
  }
  player->SetMode(PlayerMode::Moving);
  ApplyPlayerPlacement(spot.transform.position, spot.transform.rotation.ToEulerAngles().yaw);
}

void BabyDollApplication::ApplyPlayerPlacement(const Vector3 &position, float yaw) {
  player->Teleport(position);
  player->SetYaw(yaw);
  // 그리기는 이전 위치와 현재 위치를 섞으므로, 순간 이동은 이전 위치도 맞춰야 바로 새 자리에 보인다.
  previousPlayerPosition = player->GetPosition();
  previousPlayerYaw = player->GetYaw();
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
      PlacePlayerAt(*spot);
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
  rearCamEnabled = ui.rearCam; smashShakeEnabled = ui.smashShake; playerFurEnabled = ui.playerFur; stitchFurEnabled = ui.stitchFur;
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
  // 메뉴 화면의 지난 프레임 배치로 마우스 아래 칸을 찾는다. 화면이 아직 안 떴으면
  // 판정 함수가 모두 -1(또는 false)을 돌려준다.
  const auto cursor = ViewportCursor(input);
  if (ui.screen == 3) {
    const auto keyRowAt = [this](Vector2 p) {
      const int action = menuScreens.KeyActionAt(p);
      return action < 0 ? -1 : KeyBindingLayout::RowOf(action);
    };
    const auto closeAt = [this](Vector2 p) { return menuScreens.CloseAt(p); };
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
  if (ui.screen == 0 && (fresh || clear)) {
    using CreditsInput = BabyDoll::WidgetLogic::CreditsView::InputResult;
    const auto result = menuScreens.HandleCreditsInput(input, cursor);
    if (result == CreditsInput::Toggled)
      audio.PlayInterface("ui_select");
    if (result != CreditsInput::Unhandled)
      return true;
  }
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
    rearCamEnabled = ui.rearCam; smashShakeEnabled = ui.smashShake; playerFurEnabled = ui.playerFur; stitchFurEnabled = ui.stitchFur;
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
    const int hoveredTab = cursor ? menuScreens.SettingsTabAt(*cursor) : -1;
    const int hoveredRow =
        cursor ? menuScreens.SettingsRowAt(*cursor, int(items.size())) : -1;
    if (moved && hoveredRow >= 0 && ui.selected != hoveredRow + 1) {
      ui.selected = hoveredRow + 1;
      ui.resetArmed = false;
    }
    // 슬라이더는 누른 채 끌어서 값을 바꾼다.
    if (cursor && hoveredRow >= 0 && input.IsKeyDown(Key::MouseLeft) &&
        SettingsMenu::IsSlider(items[hoveredRow]))
      if (const auto t = menuScreens.SettingsSliderAt(*cursor, hoveredRow)) {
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
      ui.screen == 0 && cursor ? menuScreens.MenuRowAt(*cursor, count) : -1;
  if (moved && hoveredMenu >= 0 && ui.selected != hoveredMenu) {
    ui.selected = hoveredMenu;
    ui.resetArmed = false;
  }
  for (const auto &e : input.GetFrameEvents())
    if (e.type == KeyEventType::Pressed) {
      auto key = e.key;
      // 메뉴 화면의 "Esc 닫기" 칸 클릭은 Esc와 같다.
      if (key == Key::MouseLeft && cursor && menuScreens.CloseAt(*cursor))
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
          if (const int tab = menuScreens.SettingsTabAt(*cursor); tab >= 0) {
            ui.settingsTab = tab;
            ui.selected = 0;
            ui.resetArmed = false;
            ui.settingsMessage.clear();
            continue;
          }
          const int row = menuScreens.SettingsRowAt(*cursor, int(items.size()));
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
          // From the title of a map just opened, start right here: reopening
          // it froze the screen for 1-2 s (map load and navigation rebuild).
          if (CanReopenFirstLevel() && !(fresh && runUntouched))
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
        } else if ((action == "타이틀로" || action == "메인으로 나가기") && CanReopenFirstLevel()) {
          // After the last floor, or leaving a run from the Esc menu: open the
          // first floor afresh at its title screen. 게임 시작 then starts at
          // once (runUntouched); resetting in place made it reopen the map.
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
  const bool fresh = StartScreenOpen(),
             clear = progress.stage == EscapeStage::Cleared;
  const bool menu = (paused || scenarioEscMenu || clear) && !captured &&
                    levelScenario->readID.empty();
  const float fade =
      menu ? 1.f
           : std::clamp((ui.transition - (ui.transitionDuration - .3f)) / .3f,
                        0.f, 1.f);
  UpdateMenuScreens(input, menu, fade, MenuRows(fresh, clear, HasSavedRun()), elapsed);
  // 타이틀 화면만 조금 밝게(titleBrightness 배율, 노출 EV로 더한다). 게임으로 넘어가는
  // 카메라 전환 동안 원래 노출로 서서히 돌아온다.
  if (camera) {
    if (titleExposureCamera != camera) {
      titleExposureCamera = camera;
      titleExposureEV = 0.f;
    }
    const float weight = fresh ? 1.f
                               : ui.transition > 0 ? ui.transition / (std::max)(ui.transitionDuration, .01f)
                                                   : 0.f;
    const float ev = std::log2(levelScenario->Tune("titleBrightness", 1.05f)) * weight;
    if (ev != titleExposureEV && camera->SetExposure(camera->GetExposure() - titleExposureEV + ev))
      titleExposureEV = ev;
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
