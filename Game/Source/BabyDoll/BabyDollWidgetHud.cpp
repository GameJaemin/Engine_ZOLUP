#include "BabyDollApplication.h"
#include "Component/CameraComponent.h"
#include "ContentSceneState.h"
#include "HandInventoryComponent.h"
#include "HudStyle.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "RearCameraComponent.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cstdio>
namespace {
std::optional<Vector2> Project(CameraComponent &camera, Vector3 source) {
  CameraViewInfo view;
  Matrix4x4 projection;
  if (!camera.GetCameraViewInfo(view) ||
      !view.CalculateProjectionMatrix(1920.f / 1080, projection))
    return {};
  const auto m = view.CalculateViewMatrix() * projection;
  float w = source.x * m.m[0][3] + source.y * m.m[1][3] + source.z * m.m[2][3] +
            m.m[3][3];
  if (w <= .01f)
    return {};
  float x = (source.x * m.m[0][0] + source.y * m.m[1][0] +
             source.z * m.m[2][0] + m.m[3][0]) /
            w,
        y = (source.x * m.m[0][1] + source.y * m.m[1][1] +
             source.z * m.m[2][1] + m.m[3][1]) /
            w;
  if (std::abs(x) > .94f || std::abs(y) > .9f)
    return {};
  return Vector2{(x + 1) * 960, (1 - y) * 540};
}
} // namespace
void BabyDollApplication::SetWidgetWorld(World *target) {
  if (widgetWorld == target)
    return;
  widgetWorld = target;
  if (playerUi) {
    playerUi->game.root.Attach(GetWidgetWorld());
    playerUi->modal.root.Attach(GetWidgetWorld());
    playerUi->hud.Attach(GetWidgetWorld());
  }
  interactionPrompt.Detach();
  UpdateInteractionPrompt();
}
void BabyDollApplication::UpdateWidgetHud(float elapsed) {
  if (!playerUi || !levelScenario)
    return;
  auto &h = playerUi->game;
  auto &s = *levelScenario;
  using namespace BabyDollHudStyle;
  h.root.Attach(GetWidgetWorld());
  h.root.Fade(0);
  const bool visible = !StartScreenOpen() && !inspect &&
                       progress.stage != EscapeStage::Cleared &&
                       s.readID.empty();
  h.fade = std::clamp(h.fade + (visible ? elapsed : -elapsed) / .15f, 0.f, 1.f);
  if (!visible && h.fade <= 0)
    return;
  char b[100];
  std::snprintf(b, sizeof(b), "%.0f", heart->GetBPM());
  h.root.Set(h.bpm, b, {48, -105}, {0, 1}, {0, 1}, 1, White);
  // Sparse QRS segments, with no horizontal baseline.
  auto waveform = [](float p) {
    return p < .06f   ? -p / .06f * .35f
           : p < .12f ? (p - .06f) / .06f * 1.35f - .35f
           : p < .18f ? 1 - (p - .12f) / .06f * 1.5f
           : p < .24f ? -.5f + (p - .18f) / .06f * .5f
                      : 0.f;
  };
  float previous = 0;
  for (int i = 0; i < 64; ++i) {
    float phase = std::fmod(gameTime * heart->GetBPM() / 60 - i / 64.f + 100.f,
                            1.f),
          q = waveform(phase);
    float y = 1000 - q * 30, py = 1000 - previous * 30;
    h.root.Set(h.ecg[i], "", {48 + i * 3.f, (std::min)(y, py)},
               {3, (std::max)(std::abs(y - py), 2.f)}, {},
               std::abs(q) + std::abs(previous) > .01f ? 1.f : 0.f, Red);
    previous = q;
  }
  const int next = player->GetNextFoot();
  const bool wasd = soloControls && freeMove && !OnlineActive();
  h.root.Set(h.movement, inputAdapter.keys.Movement(), {0, -100}, {.5f, 1}, {.5f, .5f}, wasd ? 1.f : 0.f);
  for (int i = 0; i < 2; ++i) {
    Key key = i == 0 ? inputAdapter.keys[GameKeyBindings::LeftFoot] : inputAdapter.keys.RightFoot(soloControls);
    h.root.Set(h.feet[i], KeyImage(key), {-68.f + i * 80, -100}, {56, 56},
               {.5f, 1}, wasd ? 0.f : (next < 0 || next == i) ? 1.f : .18f,
               i == 0 ? P1 : P2);
    h.root.Set(h.footLabels[i],GameKeyBindings::Name(key),{-40.f+i*80,-88},{.5f,1},{.5f,0},
               !wasd && KeyImage(key).empty() ? (next<0 || next==i ? 1.f:.18f) : 0.f);
  }
  for (int i = 0; i < 2; ++i)
    h.root.Set(h.errors[i], MistakeImage(i), {i * 960.f, 0}, {960, 1080}, {},
               std::clamp(footErrorTime[i] / .32f, 0.f, 1.f), Red);
  // v5 4.7/4.8 카드키 칸: 우하단에 늘 보이는 1칸, 카드키를 얻으면 아이콘이 켜진다.
  const int cardID = inventory->GetCard();
  if (cardID != h.lastCard) {
    if (cardID != 0)
      h.cardSince = gameTime;
    h.lastCard = cardID;
  }
  const bool card = cardID != 0;
  std::string cardIcon = KeycardImage();
  for (const auto &v : contentScene->gameplay)
    if (card && v.item.keyID == cardID && !v.item.inventoryIcon.empty()) {
      cardIcon = v.item.inventoryIcon;
      break;
    }
  const float slot = 96, slotX = 1920 - Margin - slot,
              slotY = 1080 - Margin - slot;
  const float since = gameTime - h.cardSince,
              appear = card ? std::clamp(since / .15f, 0.f, 1.f) : 0.f,
              pop = card && since < .2f ? 1 + .12f * std::sin(since / .2f * 3.1415927f) : 1.f;
  h.root.Set(h.card, {slotX, slotY}, {slot, slot}, card ? .8f : .5f,
             card ? Vector3{.05f, .05f, .05f} : Vector3{.025f, .025f, .025f});
  const float icon = 72 * pop;
  h.root.Set(h.cardIcon, cardIcon,
             {slotX + (slot - icon) / 2, slotY + (slot - icon) / 2},
             {icon, icon}, {}, appear, White);
  h.root.Set(h.cardText, "카드키", {-Margin - slot / 2, -Margin - slot - 18},
             {1, 1}, {.5f, .5f}, appear * .8f, White);
  std::string held;
  for (const auto &v : contentScene->gameplay)
    if (v.acquired && inventory->Holds(v.item.keyID)) {
      held = "들고 있는 물건: " + v.item.name;
      break;
    }
  h.root.Set(h.held, held, {-Margin, -194}, {1, 1}, {1, 1});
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
      Vector2 pos{960, 750};
      Vector3 source{};
      bool found = false;
      if (auto *v = ScenarioBinding(s.radioSayID); v && v->acquired) {
        source = player->GetPosition() + Vector3{0, 150, 0};
        found = true;
      } else if (auto *item = s.Find(s.radioSayID)) {
        source = item->transform.position + Vector3{0, 60, 0};
        found = true;
      }
      if (found)
        if (auto p = Project(*camera, source))
          pos = *p;
      pos.x = std::clamp(pos.x, 280.f, 1640.f);
      pos.y = std::clamp(pos.y, 140.f, 770.f);
      h.root.Set(h.radio, text, pos, {}, {.5f, 1});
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
      if (auto p = Project(*camera, exit + Vector3{0, 8, 0}))
        h.root.Set(h.exitArrow, "↑", *p, {}, {.5f, .5f});
  }
  h.root.Fade(h.fade);
}
