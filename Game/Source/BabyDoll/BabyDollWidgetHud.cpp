#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "ContentSceneState.h"
#include "HandInventoryComponent.h"
#include "HudProjection.h"
#include "HudStyle.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "RearCameraComponent.h"
#include "Component/SceneCapture2DComponent.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
namespace {
using BabyDoll::ProjectToHud;
} // namespace
void BabyDollApplication::UpdateWidgetHud(float elapsed) {
  if (!playerUi || !levelScenario)
    return;
  auto &h = playerUi->game;
  auto &s = *levelScenario;
  using namespace BabyDollHudStyle;
  h.root.Attach(GetWidgetWorld());
  h.root.Fade(0);
  h.bodyHeart.Step(heart->GetBPM(), gameTime);
  h.heartMonitor.Step(heart->GetBPM(), gameTime);
  // 적에게 잡힌 점프스케어 동안에는 HUD를 모두 끈다.
  const bool jumpscare = player->GetMode() == PlayerMode::Caught && !caughtByHazard;
  // 대본이 튼 컷신(sequence) 동안에는 HUD를 모두 끈다(Unreal bHideHud).
  const bool visible = !StartScreenOpen() && !inspect && !jumpscare &&
                       progress.stage != EscapeStage::Cleared &&
                       s.readID.empty() && !ScenarioSequencePlaying();
  h.fade = std::clamp(h.fade + (visible ? elapsed : -elapsed) / .15f, 0.f, 1.f);
  // 연출 중(컷·시작 연출) HUD 숨김(UI 기획서 v2 29장). 위 기존 조건과 따로 계산해서
  // 곱한다. 컷 자막만 예외로 맨 끝에서 기존 페이드만 걸어 다시 그린다.
  // HUD를 고치거나 새로 더하면 h.fade 대신 hudFade를 쓴다.
  const float hudFade = h.fade * UpdateCinematicHide(elapsed);
  if (!visible && h.fade <= 0) {
    // 위젯 파일 발 버튼·초반 조작 안내는 이 루트 밖에 있으므로 따로 숨긴다.
    UpdateFootTurnScreen(elapsed, 0, false);
    UpdateTutorialScreen(elapsed, 0, false);
    UpdateRearCamScreen(0);
    return;
  }
  // 설정 "심장 시각 효과"를 켰을 때만 가슴 위 심장을 그린다.
  if (visible && playerUi->heartVisual && !respawnWaiting && !characterHiddenByCamera &&
      player->GetMode() != PlayerMode::Caught)
    h.bodyHeart.Draw(h.root, *camera, playerAnimator,
                     player->GetPosition() + Vector3{0, 72, 0}, space);
  char b[100];
  // UI 기획서 v1 7쪽: 심박은 오른쪽 아래 안전 영역의 280×110 패널(숨어 있을 때도 같다).
  // 화면 오른쪽 아래 모서리에 앵커를 두어 화면 비율이 바뀌어도 모서리에 붙어 있다.
  // 설정 "심박 표시"를 끄면 그리지 않는다(위젯은 매 프레임 Fade(0)로 숨겨진다).
  if (playerUi->heartMonitor)
    h.heartMonitor.Draw(h.root, {1, 1},
                        {-SafeSide - BabyDoll::HeartMonitorHud::Width,
                         -SafeBottom - BabyDoll::HeartMonitorHud::Height},
                        config.heartRest, config.heartAudible,
                        config.heartMaximum, legacyHudUi);
  const int next = player->GetNextFoot();
  const bool footHint = !playerUi || playerUi->footHint;
  const bool wasd = soloControls && freeMove && !OnlineActive();
  h.root.Set(h.movement, inputAdapter.keys.Movement(), {0, -100}, {.5f, 1}, {.5f, .5f}, wasd ? 1.f : 0.f);
  // 발 차례 버튼은 위젯 파일 화면(WidgetLogic/Hud/FootTurnView)이 그린다. 그 화면을
  // 못 쓰거나 개발자 도구 '옛 HUD 화면'이 켜져 있으면 아래 옛 버튼을 그린다.
  const bool widgetFeet = UpdateFootTurnScreen(elapsed, hudFade, !wasd);
  // 초반 조작 안내(발 버튼 위 판). 새 게임에서만 뜨고, WASD 자유 이동에는 뜨지 않는다.
  UpdateTutorialScreen(elapsed, hudFade, !wasd);
  for (int i = 0; !widgetFeet && i < 2; ++i) {
    Key key = i == 0 ? inputAdapter.keys[GameKeyBindings::LeftFoot] : inputAdapter.keys.RightFoot(soloControls);
    // 설정 "발 차례 안내 표시"를 끄면 차례 강조(색 · 흐림) 없이 두 버튼을 똑같이 보여 준다.
    const bool turn = !footHint || next < 0 || next == i;
    h.root.Set(h.feet[i], KeyImage(key), {-68.f + i * 80, -100}, {56, 56},
               {.5f, 1}, wasd ? 0.f : turn ? 1.f : .18f,
               !footHint ? White : i == 0 ? P1 : P2);
    h.root.Set(h.footLabels[i],GameKeyBindings::Name(key),{-40.f+i*80,-88},{.5f,1},{.5f,0},
               !wasd && KeyImage(key).empty() ? (turn ? 1.f:.18f) : 0.f);
  }
  // 숨는 책상 아래: 화면 외곽에 검은 그라데이션을 0.35초에 걸쳐 깔고 나오면 걷어 낸다.
  const bool hiding = player->GetMode() == PlayerMode::Hidden;
  h.hideShadeAlpha = std::clamp(h.hideShadeAlpha + (hiding ? elapsed : -elapsed) / .35f, 0.f, 1.f);
  h.root.SetFill(h.hideShade, HideVignetteImage(), h.hideShadeAlpha,
                 Vector3{0, 0, 0});
  // 설정 "발 실수 붉은 화면"을 켰을 때만 틀린 발 쪽 절반을 붉게 번지게 한다.
  if (playerUi->mistakeFlash)
    for (int i = 0; i < 2; ++i)
      h.root.SetStretch(h.errors[i], MistakeImage(i), {i * .5f, 0},
                        {i * .5f + .5f, 1},
                        std::clamp(footErrorTime[i] / .32f, 0.f, 1.f), Red);
  // UI 기획서 v2 3.2: 카드키 칸은 왼쪽 아래 150×150 한 칸이고 카드키가 있을 때만 보인다.
  // 문을 여는 카드키(카드 칸)와 스토리 카드(임시 직원 카드·마스터 카드 권한)를 함께 표시한다.
  int cardID = inventory->GetCard();
  std::string cardRole;
  if (cardID == 0)
    for (const char *role : {"card2", "card1"})
      if (s.Flag(role)) {
        cardID = role[4] == '2' ? -2 : -1;
        cardRole = role;
        break;
      }
  if (cardID != h.lastCard) {
    if (cardID != 0)
      h.cardSince = gameTime;
    h.lastCard = cardID;
  }
  const bool card = cardID != 0;
  std::string cardIcon = KeycardImage(legacyHudUi);
  for (const auto &v : contentScene->gameplay)
    if (card && !v.item.inventoryIcon.empty() &&
        (cardRole.empty() ? v.item.keyID == cardID : v.item.role == cardRole)) {
      cardIcon = v.item.inventoryIcon;
      break;
    }
  // 왼쪽 아래 모서리 앵커 기준.
  const float slot = 150, slotX = SafeSide, slotY = -SafeBottom - slot;
  const float since = gameTime - h.cardSince,
              appear = card ? std::clamp(since / .15f, 0.f, 1.f) : 0.f,
              pop = card && since < .2f ? 1 + .12f * std::sin(since / .2f * 3.1415927f) : 1.f;
  h.root.Set(h.card, {slotX, slotY}, {slot, slot}, appear * .8f,
             Vector3{.05f, .05f, .05f}, {0, 1});
  const float icon = 112 * pop;
  h.root.Set(h.cardIcon, cardIcon,
             {slotX + (slot - icon) / 2, slotY + (slot - icon) / 2},
             {icon, icon}, {0, 1}, appear, White);
  for (int i = 0; i < 16; ++i) {
    float a = i * 6.2831853f / 16;
    h.root.Set(h.crosshair[i], "", {std::cos(a) * 4 - 1, std::sin(a) * 4 - 1},
               {1.8f, 1.8f}, {.5f, .5f}, respawnWaiting ? 0.f : .75f);
  }
  if (h.lastSubtitle != s.subtitle) {
    h.lastSubtitle = s.subtitle;
    h.subtitleSince = s.time;
  }
  std::string subtitle;
  if (!s.subtitle.empty() && s.time - h.subtitleSince < 4) {
    subtitle = BabyDoll::HudRoot::Wrap(*h.subtitle.view, s.subtitle, 1000, 3);
    h.root.Set(h.subtitle, subtitle, {0, -260}, {.5f, 1}, {.5f, 1});
  }
  if (!s.radioSay.empty() && !s.Flag("broken:" + s.radioSayID)) {
    float age = s.time - s.radioSaySince, speed = s.Tune("radioTypeSpeed", 15);
    size_t chars = 0;
    for (unsigned char c : s.radioSay)
      chars += (c & 0xc0) != 0x80;
    if (age >= 0 && age < float(chars) / (std::max)(speed, 1.f) + 4) {
      const int maxLines = int(s.Tune("radioTextMaxLines", 3));
      // 라디오(또는 들고 있는 플레이어) 머리 위 월드 위치에 고정한다.
      // 화면 밖이나 카메라 뒤면 화면에 고정해 따라오게 하지 않고 숨긴다.
      std::optional<Vector3> radio, source;
      if (auto *v = ScenarioBinding(s.radioSayID)) {
        radio = v->acquired ? player->GetPosition() : v->item.transform.position;
        source = *radio + Vector3{0, v->acquired ? RadioHeldLift : RadioLift, 0};
      } else if (auto *item = s.Find(s.radioSayID)) {
        radio = item->transform.position;
        source = *radio + Vector3{0, RadioLift, 0};
      }
      if (source)
        if (auto p = ProjectToHud(*camera, *source, h.root.CanvasSize())) {
          if (legacyHudUi) {
            // 옛 모양: 26px 고정, 외곽선 없음.
            auto text = BabyDoll::HudRoot::Typed(s.radioSay, age, speed);
            text = BabyDoll::HudRoot::Wrap(*h.radio.view, text, 420, maxLines);
            h.root.Set(h.radio, text, *p, {}, {.5f, 1});
          } else
            // 아트 견본 모양: 거리별 크기, 검은 외곽선, 줄마다 가운데(RadioSubtitleHud).
            h.radioSubtitle.Draw(h.root, s.radioSay, size_t(age * speed), *p,
                                 PrototypeMath::Distance(player->GetPosition(), *radio),
                                 maxLines);
        }
    }
  }
  if (respawnWaiting)
    h.root.Set(h.respawn, "아무 키나 눌러 일어나기", {0, 100}, {.5f, .5f},
               {.5f, .5f});
  if (scenarioShowObjective)
    h.root.Set(h.objective, s.objective, {48, 48}, {}, {}, .7f);
  if (toastTime > 0)
    h.root.Set(h.toast, BabyDoll::HudRoot::Wrap(*h.toast.view, toast, 1000, 2),
               {0, -340}, {.5f, 1}, {.5f, 1}, .8f);
  // 후방 CCTV는 위젯 파일 화면(WidgetLogic/Hud/RearCamView)이 그린다. 그 화면을 못 쓰거나
  // 개발자 도구 '옛 HUD 화면'이 켜져 있으면 아래 옛 화면을 그린다.
  const bool widgetRear = UpdateRearCamScreen(hudFade);
  if (!widgetRear && rearView->IsVisible()) {
    // 오른쪽 위 모서리 앵커 기준.
    h.root.Set(h.rear, {-436, 48}, {388, 258}, .8f, Red, {1, 0});
    // The video stops while paused; the frame and captions stay.
    auto *capture = rearView->GetCapture();
    h.root.SetRenderTarget(h.rearVideo,
                           capture ? capture->GetRenderTarget() : nullptr,
                           {-434, 82}, {384, 216}, {1, 0},
                           capture && !paused ? 1.f : 0.f);
    h.root.Set(h.rearTitle,
               std::fmod(gameTime, 1.f) < .6f ? "후방 카메라   ● 녹화"
                                              : "후방 카메라     녹화",
               {-420, 52}, {1, 0}, {}, 1, White);
    std::snprintf(
        b, sizeof(b), "그것과의 거리 %04.1f m",
        PrototypeMath::Distance(player->GetPosition(), brain->GetPosition()) /
            100);
    h.root.Set(h.rearDistance, b, {-56, 300}, {1, 0}, {1, 1});
  }
  if (player->GetMode() == PlayerMode::Hidden && occupiedTable >= 0 &&
      occupiedTable < int(tables.size())) {
    const auto *table = tables[occupiedTable];
    Vector3 exit;
    if (table &&
        table->FindExit(orbit->GetYaw(), brain->GetPosition(), space, exit,
                        false, config.playerRadius, config.playerHeight))
      if (auto p = ProjectToHud(*camera, exit + Vector3{0, 8, 0},
                                h.root.CanvasSize()))
        h.root.Set(h.exitArrow, "↑", *p, {}, {.5f, .5f});
  }
  h.root.Fade(hudFade);
  // 컷 자막은 연출 중에도 보여야 하므로 연출 값을 빼고 기존 페이드만 걸어 다시 그린다
  // (Fade는 그 프레임에 Set한 알파에 곱하므로 뒤에서 Set하면 덮어쓴다).
  if (!subtitle.empty())
    h.root.Set(h.subtitle, subtitle, {0, -260}, {.5f, 1}, {.5f, 1}, h.fade);
}
float BabyDollApplication::UpdateCinematicHide(float elapsed) {
  BabyDoll::WidgetLogic::CinematicHideRules rules;
  bool cut = false;
  if (levelScenario) {
    const auto &s = *levelScenario;
    rules.cut = s.Tune("hudHideCut", 1) > 0;
    rules.intro = s.Tune("hudHideIntro", 1) > 0;
    rules.introDelay = s.Tune("hudIntroDelay", 0);
    // PresentScenarioCamera가 카메라를 잡는 조건과 같다(일반 컷 + 스티치 라디오 접근 연출).
    cut = s.cut > 0 || (s.moving && s.moveID == "radio.target");
  }
  return cinematicHide.Update(gameTime, elapsed, cut, wakeLockRemaining > 0, rules);
}
float BabyDollApplication::HazardDeathSeconds() const {
  return levelScenario ? (std::max)(1.0f, levelScenario->Tune("hazardDeathSeconds", 3.0f)) : 3.0f;
}
void BabyDollApplication::UpdateWidgetLevelFade(float elapsed) {
  if (!playerUi || !levelScenario)
    return;
  auto &ui = *playerUi;
  ui.levelFade.Attach(GetWidgetWorld());
  // 파쇄기 사망: 0.6초에 검게 바뀌고 '사망'이 떠 있다가, 체크포인트에서 되살아나면 0.8초에 걸쳐 걷힌다.
  const bool hazardDeath = player && player->GetMode() == PlayerMode::Caught && caughtByHazard;
  ui.deathShade = hazardDeath ? std::clamp(caughtTime / .6f, 0.f, 1.f)
                              : (std::max)(0.f, ui.deathShade - elapsed / .8f);
  const float deathText = hazardDeath ? std::clamp((caughtTime - .5f) / .5f, 0.f, 1.f) : ui.deathShade;
  ui.levelFade.Set(ui.deathTitle, "사망", {0, -24}, {.5f, .5f}, {.5f, .5f}, deathText, BabyDollHudStyle::Red);
  ui.levelFade.Set(ui.deathText, "파쇄기에 휘말렸다", {0, 48}, {.5f, .5f}, {.5f, .5f}, deathText * .85f, BabyDollHudStyle::White);
  const float fade = (std::max)(LevelFadeAlpha(), ui.deathShade);
  ui.levelFade.SetFill(ui.levelFadeShade, "", fade, {0, 0, 0});
  // While leaving for another map, "moving" fades in over the last 40%.
  const float text = !levelTransition.level.empty() && fade > .6f
                         ? (fade - .6f) / .4f
                         : 0.f;
  ui.levelFade.Set(ui.levelFadeText, "이동 중...", {-48, -40}, {1, 1}, {1, 1},
                   text, BabyDollHudStyle::White);
}
