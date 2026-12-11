#include "AssetManager.h"
#include "BabyDollApplication.h"
#include "BabyDollV4.h"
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
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
namespace {
std::vector<std::string> MenuRows(bool fresh, bool clear, bool saved) {
  if (clear)
    return {"다시 하기", "타이틀로"};
  if (fresh) {
    std::vector<std::string> r;
    if (saved)
      r.push_back("계속하기");
    r.insert(r.end(), {"게임 시작", "설정", "나가기"});
    return r;
  }
  return {"계속하기", "조작 가이드", "설정", "나가기"};
}
} // namespace
void BabyDollApplication::BeginWidgetRun(bool load) {
  auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
  const auto from = t->GetWorldTransform();
  const float fov = camera->GetVerticalFovDegrees();
  if (load && !LoadCheckpoint()) {
    toast = "저장된 진행을 불러오지 못했다";
    toastTime = 3;
    return;
  }
  if (!load)
    ResetRun();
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
  orbit->Reset(player->GetPosition() + Vector3{0, config.cameraAimHeight, 0},
               player->GetYaw(), config);
}
bool BabyDollApplication::HandleWidgetMenu(const InputState &input,
                                           float elapsed) {
  if (!levelScenario)
    return false;
  if (!playerUi) {
    playerUi = std::make_unique<PlayerUi>();
    playerUi->sensitivity = config.mouseSensitivity;
    playerUi->Load();
    // Editor/test sessions keep their explicit input profile on initialization.
    if (contentScene && contentScene->testing) {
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
    SaveCheckpoint(mapStandalone); // the game saves the arrival; editor Play keeps it in memory
  }
  if (OnlineActive()) {
    soloControls = freeMove = false;
    return false;
  }
  auto &ui = *playerUi;
  soloControls = ui.soloControls;
  freeMove = soloControls && ui.soloWasd;
  config.mouseSensitivity = ui.sensitivity;
  engine->GetAudioSystem().SetMasterVolume(ui.volume);
  if (v4)
    v4->assistEnabled = !ui.disableAssist;
  const bool fresh = StartScreenOpen(),
             clear = progress.stage == EscapeStage::Cleared;
  const bool menu = (paused || scenarioEscMenu || clear) && !captured &&
                    levelScenario->readID.empty();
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
  if (ui.screen == 3) {
    if (HandleKeyBindingMenu(ui, input) && !ui.Save()) {
      toast = "설정을 저장하지 못했다";
      toastTime = 3;
    }
    inputAdapter.keys = ui.bindings;
    return true;
  }
  const int count = ui.screen == 1 ? 7 : ui.screen == 2 ? 1 : int(rows.size());
  for (const auto &e : input.GetFrameEvents())
    if (e.type == KeyEventType::Pressed) {
      if (e.key == Key::Escape) {
        if (ui.screen) {
          ui.screen = ui.selected = 0;
        } else if (!fresh && !clear)
          ResumeScenarioGuide();
        continue;
      }
      if (e.key == Key::Up || e.key == Key::W)
        ui.selected = (ui.selected + count - 1) % count;
      if (e.key == Key::Down || e.key == Key::S)
        ui.selected = (ui.selected + 1) % count;
      if (ui.screen == 1 && (e.key == Key::Left || e.key == Key::Right ||
                             e.key == Key::T || e.key == Key::Enter)) {
        float sign = e.key == Key::Left ? -1.f : 1.f;
        if (ui.selected == 6) {
          if (e.key == Key::Enter || e.key == Key::T) {
            ui.screen = 3;
            ui.selected = 0;
            ui.captureBinding = -1;
            ui.bindingMessage.clear();
          }
          continue;
        }
        if (ui.selected == 0)
          ui.volume = std::clamp(ui.volume + sign * .05f, 0.f, 1.f);
        if (ui.selected == 1)
          ui.sensitivity = std::clamp(ui.sensitivity + sign * .01f, .01f, 1.f);
        if (ui.selected == 2)
          ui.disableAssist = !ui.disableAssist;
        if (ui.selected == 3)
          ui.soloControls = !ui.soloControls;
        if (ui.selected == 4)
          ui.soloWasd = !ui.soloWasd;
        if (ui.selected == 5)
          ui.resolution =
              (ui.resolution +
               (sign < 0 ? int(PlayerUi::Resolutions.size()) - 1 : 1)) %
              int(PlayerUi::Resolutions.size());
        soloControls = ui.soloControls;
        freeMove = soloControls && ui.soloWasd;
        config.mouseSensitivity = ui.sensitivity;
        engine->GetAudioSystem().SetMasterVolume(ui.volume);
        if (!ui.Save()) {
          toast = "설정을 저장하지 못했다";
          toastTime = 3;
        }
      } else if (e.key == Key::Enter || e.key == Key::T) {
        if (ui.screen == 2) {
          ui.screen = ui.selected = 0;
          continue;
        }
        if (ui.screen)
          continue;
        const auto action = rows[ui.selected];
        if (action == "설정") {
          ui.screen = 1;
          ui.selected = 0;
        } else if (action == "조작 가이드") {
          ui.screen = 2;
          ui.selected = 0;
        } else if (action == "게임 시작" || action == "다시 하기") {
          // A later floor map in the game launcher: a new game starts on 1F.
          if (mapStandalone && !mapFirstLevel.empty())
            requestedLevel = mapFirstLevel;
          else
            BeginWidgetRun(false);
        }
        else if (action == "계속하기") {
          if (fresh)
            BeginWidgetRun(true);
          else
            ResumeScenarioGuide();
        } else if (action == "타이틀로" || (!fresh && action == "나가기")) {
          ResetRun(false);
          paused = true;
          scenarioEscMenu = false;
          SetCaptured(false);
          ui.screen = ui.selected = 0;
        } else if (engine)
          engine->RequestExit();
      }
    }
  return true;
}
void BabyDollApplication::UpdateWidgetMenus(const InputState &input,
                                            float elapsed) {
  if (!playerUi || !levelScenario || OnlineActive())
    return;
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
  if (menu || fade > 0) {
    ui.hud.Set(ui.shade, TitleShade(), {0, 0}, {1920, 1080}, {}, fade);
    ui.title.view->SetFont(AssetManager::Get().LoadFont(
        fresh && ui.screen == 0 ? TitleFont() : BodyFont()));
    ui.title.view->SetFontSize(fresh && ui.screen == 0 ? 108.f : Large);
    ui.hud.Set(ui.title,
               ui.screen == 3            ? "키 설정"
               : fresh && ui.screen == 0 ? "BABY DOLL"
               : clear                   ? "탈출 성공"
               : ui.screen == 1          ? "설정"
               : ui.screen == 2          ? "조작 가이드"
                                         : "메뉴",
               {96, 185}, {}, {}, fade);
    auto rows = MenuRows(fresh, clear, HasSavedRun());
    if (ui.screen == 1) {
      char a[100], b[100];
      std::snprintf(a, sizeof(a), "마스터 볼륨   %d%%",
                    int(ui.volume * 100 + .5f));
      std::snprintf(b, sizeof(b), "마우스 감도   %.2f", ui.sensitivity);
      rows = {
          a, b,
          std::string("도움 기능 끄기   ") +
              (ui.disableAssist ? "켜짐" : "꺼짐"),
          std::string("플레이 모드   ") + (ui.soloControls ? "솔로" : "협동"),
          std::string("솔로 이동   ") + (ui.soloWasd ? "방향 이동" : inputAdapter.keys.Feet(true)+" 교대")};
      const auto resolution = PlayerUi::Resolutions[ui.resolution];
      rows.push_back(ui.resolution == 0
                         ? "해상도   자동 (화면에 맞춤)"
                         : "해상도   " + std::to_string(resolution[0]) + " × " +
                               std::to_string(resolution[1]));
      rows.push_back("키 설정");
      for (int i = 0; i < 2; ++i) {
        const float value = i == 0 ? ui.volume : (ui.sensitivity - .01f) / .99f;
        ui.hud.Set(ui.sliderTracks[i], SliderTrack(), {520, 412.f + i * 64},
                   {280, 8}, {}, fade * .55f);
        ui.hud.Set(ui.sliderHandles[i], SliderHandle(),
                   {520 + value * 264, 402.f + i * 64}, {16, 28}, {},
                   fade * (ui.selected == i ? 1.f : .5f));
      }
    }
    if (ui.screen == 2) {
      const std::string movement =
          soloControls && freeMove
              ? inputAdapter.keys.Movement()
              : inputAdapter.keys.Feet(soloControls) + " : 양발 번갈아 걷기";
      const std::string use =
          GameKeyBindings::Name(inputAdapter.Use(soloControls));
      rows = {movement + "\n마우스 : 시야 돌리기\n" + use +
              " : 상호작용 / 아이템 내려놓기\n테이블에서 " + use +
              " 누르기 : 숨기\nEsc : 메뉴 / 열린 화면 닫기"};
    }
    if (ui.screen == 3) {
      rows.clear();
      for (int i = 0; i < GameKeyBindings::Count; ++i)
        rows.push_back(std::string(GameKeyBindings::ActionName(i)) + "   " +
                       (ui.captureBinding == i
                            ? "[ 입력 대기 ]"
                            : GameKeyBindings::Name(ui.bindings.values[i])));
      rows.push_back("기본 키로 초기화");
    }
    const int firstRow =
        ui.screen == 3
            ? std::clamp(ui.selected - 3, 0, int(rows.size() - ui.rows.size()))
            : 0;
    for (size_t i = firstRow; i < rows.size() && i < firstRow + ui.rows.size();
         ++i)
      ui.hud.Set(ui.rows[i - firstRow],
                 (ui.screen != 2 && int(i) == ui.selected ? "›  " : "    ") +
                     rows[i],
                 {100, 390 + float(i - firstRow) * 64}, {}, {},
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
    if (ui.screen == 3)
      notice = ui.bindingMessage.empty()
                   ? "동작 선택 → Enter → 사용할 키 입력 · 모드 안의 중복 키는 "
                     "사용할 수 없습니다"
                   : ui.bindingMessage;
    if (clear) {
      char b[120];
      std::snprintf(b, sizeof(b), "클리어 시간 %02d:%02d · 잡힌 횟수 %d",
                    int(clearTime) / 60, int(clearTime) % 60, deaths);
      notice = b;
    }
    if (toastTime > 0)
      notice = toast;
    ui.hud.Set(ui.notice, notice, {100, 320}, {}, {}, fade, Gray);
    ui.hud.Set(
        ui.hint,
        ui.screen == 3 ? "↑ ↓ 선택 · Enter 변경 · Esc 돌아가기\nEsc / Enter / "
                         "Tab / Space는 공통 조작 키로 유지됩니다"
        : ui.screen == 1
            ? "← → 값 변경     Esc 돌아가기\n해상도는 게임 화면 기준 · 창보다 "
              "크면 화면에 맞춤"
            : "↑ ↓ 또는 W / S 선택     Enter 또는 T 결정     Esc 돌아가기",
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
