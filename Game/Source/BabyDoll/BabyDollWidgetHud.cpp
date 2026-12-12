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
  const bool visible = !StartScreenOpen() && !inspect &&
                       progress.stage != EscapeStage::Cleared &&
                       s.readID.empty();
  h.fade = std::clamp(h.fade + (visible ? elapsed : -elapsed) / .15f, 0.f, 1.f);
  if (!visible && h.fade <= 0)
    return;
  if (visible && !respawnWaiting && !characterHiddenByCamera && player->GetMode() != PlayerMode::Caught)
    h.bodyHeart.Draw(h.root, *camera, playerAnimator,
                     player->GetPosition() + Vector3{0, 72, 0}, space);
  char b[100];
  // UI 기획서 v2 3.1: 심박은 오른쪽 아래 안전 영역의 280×110 패널. 숫자(56px) 왼쪽,
  // "BPM"(20px)은 숫자 아래, 심전도(130×44)는 오른쪽.
  constexpr float heartW = 280, heartH = 110, heartPad = 16, ecgW = 130, ecgH = 44;
  const float heartX = 1920 - SafeSide - heartW, heartY = 1080 - SafeBottom - heartH;
  const float numberLeft = heartX + heartPad - 1920;
  std::snprintf(b, sizeof(b), "%.0f", heart->GetBPM());
  h.root.Set(h.bpm, b, {numberLeft, heartY + heartPad + 62 - 1080}, {1, 1}, {0, 1}, 1, White);
  h.root.Set(h.bpmLabel, "BPM", {numberLeft + 2, heartY + heartPad + 64 - 1080}, {1, 1}, {0, 0}, .8f, White);
  // Sparse QRS segments, with no horizontal baseline.
  auto waveform = [](float p) {
    return p < .06f   ? -p / .06f * .35f
           : p < .12f ? (p - .06f) / .06f * 1.35f - .35f
           : p < .18f ? 1 - (p - .12f) / .06f * 1.5f
           : p < .24f ? -.5f + (p - .18f) / .06f * .5f
                      : 0.f;
  };
  float previous = 0;
  const float ecgX = heartX + heartW - heartPad - ecgW,
              ecgMid = heartY + heartH * .5f, ecgStep = ecgW / 64,
              ecgScale = ecgH / 1.85f;
  for (int i = 0; i < 64; ++i) {
    float phase = std::fmod(gameTime * heart->GetBPM() / 60 - i / 64.f + 100.f,
                            1.f),
          q = waveform(phase);
    float y = ecgMid - q * ecgScale, py = ecgMid - previous * ecgScale;
    h.root.Set(h.ecg[i], "", {ecgX + i * ecgStep, (std::min)(y, py)},
               {ecgStep + .2f, (std::max)(std::abs(y - py), 2.f)}, {},
               std::abs(q) + std::abs(previous) > .01f ? 1.f : 0.f, Red);
    previous = q;
  }
  const int next = player->GetNextFoot();
  const bool footHint = !playerUi || playerUi->footHint;
  const bool wasd = soloControls && freeMove && !OnlineActive();
  h.root.Set(h.movement, inputAdapter.keys.Movement(), {0, -100}, {.5f, 1}, {.5f, .5f}, wasd ? 1.f : 0.f);
  for (int i = 0; i < 2; ++i) {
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
  h.root.Set(h.hideShade, HideVignetteImage(), {0, 0}, {1920, 1080}, {},
             h.hideShadeAlpha, Vector3{0, 0, 0});
  for (int i = 0; i < 2; ++i)
    h.root.Set(h.errors[i], MistakeImage(i), {i * 960.f, 0}, {960, 1080}, {},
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
  std::string cardIcon = KeycardImage();
  for (const auto &v : contentScene->gameplay)
    if (card && !v.item.inventoryIcon.empty() &&
        (cardRole.empty() ? v.item.keyID == cardID : v.item.role == cardRole)) {
      cardIcon = v.item.inventoryIcon;
      break;
    }
  const float slot = 150, slotX = SafeSide, slotY = 1080 - SafeBottom - slot;
  const float since = gameTime - h.cardSince,
              appear = card ? std::clamp(since / .15f, 0.f, 1.f) : 0.f,
              pop = card && since < .2f ? 1 + .12f * std::sin(since / .2f * 3.1415927f) : 1.f;
  h.root.Set(h.card, {slotX, slotY}, {slot, slot}, appear * .8f,
             Vector3{.05f, .05f, .05f});
  const float icon = 112 * pop;
  h.root.Set(h.cardIcon, cardIcon,
             {slotX + (slot - icon) / 2, slotY + (slot - icon) / 2},
             {icon, icon}, {}, appear, White);
  for (int i = 0; i < 16; ++i) {
    float a = i * 6.2831853f / 16;
    h.root.Set(h.crosshair[i], "", {std::cos(a) * 4 - 1, std::sin(a) * 4 - 1},
               {1.8f, 1.8f}, {.5f, .5f}, respawnWaiting ? 0.f : .75f);
  }
  if (h.lastSubtitle != s.subtitle) {
    h.lastSubtitle = s.subtitle;
    h.subtitleSince = s.time;
  }
  if (!s.subtitle.empty() && s.time - h.subtitleSince < 4) {
    auto text = BabyDoll::HudRoot::Wrap(*h.subtitle.view, s.subtitle, 1000, 3);
    h.root.Set(h.subtitle, text, {0, -260}, {.5f, 1}, {.5f, 1});
  }
  if (!s.radioSay.empty() && !s.Flag("broken:" + s.radioSayID)) {
    float age = s.time - s.radioSaySince, speed = s.Tune("radioTypeSpeed", 15);
    size_t chars = 0;
    for (unsigned char c : s.radioSay)
      chars += (c & 0xc0) != 0x80;
    if (age >= 0 && age < float(chars) / (std::max)(speed, 1.f) + 4) {
      auto text = BabyDoll::HudRoot::Typed(s.radioSay, age, speed);
      text = BabyDoll::HudRoot::Wrap(*h.radio.view, text, 420,
                                     int(s.Tune("radioTextMaxLines", 3)));
      // 라디오(또는 들고 있는 플레이어) 머리 위 월드 위치에 고정한다.
      // 화면 밖이나 카메라 뒤면 화면에 고정해 따라오게 하지 않고 숨긴다.
      std::optional<Vector3> source;
      if (auto *v = ScenarioBinding(s.radioSayID))
        source = v->acquired ? player->GetPosition() + Vector3{0, 150, 0}
                             : v->item.transform.position + Vector3{0, 60, 0};
      else if (auto *item = s.Find(s.radioSayID))
        source = item->transform.position + Vector3{0, 60, 0};
      if (source)
        if (auto p = ProjectToHud(*camera, *source))
          h.root.Set(h.radio, text, *p, {}, {.5f, 1});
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
  if (rearView->IsVisible()) {
    h.root.Set(h.rear, {1484, 48}, {388, 258}, .8f, Red);
    // The video stops while paused; the frame and captions stay.
    auto *capture = rearView->GetCapture();
    h.root.SetRenderTarget(h.rearVideo,
                           capture ? capture->GetRenderTarget() : nullptr,
                           {1486, 82}, {384, 216}, {},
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
      if (auto p = ProjectToHud(*camera, exit + Vector3{0, 8, 0}))
        h.root.Set(h.exitArrow, "↑", *p, {}, {.5f, .5f});
  }
  h.root.Fade(h.fade);
}
void BabyDollApplication::UpdateWidgetLevelFade() {
  if (!playerUi || !levelScenario)
    return;
  auto &ui = *playerUi;
  ui.levelFade.Attach(GetWidgetWorld());
  const float fade = LevelFadeAlpha();
  ui.levelFade.Set(ui.levelFadeShade, "", {0, 0}, {1920, 1080}, {}, fade,
                   {0, 0, 0});
  // While leaving for another map, "moving" fades in over the last 40%.
  const float text = !levelTransition.level.empty() && fade > .6f
                         ? (fade - .6f) / .4f
                         : 0.f;
  ui.levelFade.Set(ui.levelFadeText, "이동 중...", {-48, -40}, {1, 1}, {1, 1},
                   text, BabyDollHudStyle::White);
}
