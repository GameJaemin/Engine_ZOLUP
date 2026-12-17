#include "HeartMonitorHud.h"
#include "AssetManager.h"
#include "HudStyle.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace BabyDoll {
namespace {
// 기획서 v1 7쪽 그림의 색 (sRGB 6fcf86 · f08c2e · e5484d 근처).
const Vector3 Calm{.44f, .81f, .53f}, Audible{.95f, .55f, .18f},
    Peak{.90f, .28f, .30f};
Vector3 Mix(const Vector3 &a, const Vector3 &b, float t) {
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}
} // namespace

void HeartMonitorHud::Build(HudRoot &root) {
  plate = root.AddImage();
  const auto barlow = AssetManager::Get().LoadFont(BabyDollHudStyle::KeyGlyphFont());
  artNumber = root.AddText(BabyDollHudStyle::HeartNumberSize);
  artUnit = root.AddText(BabyDollHudStyle::HeartUnitSize);
  artNumber.view->SetFont(barlow);
  artUnit.view->SetFont(barlow);
  danger = root.AddImage();
  for (auto &v : artOutline)
    v = root.AddImage();
  for (auto &v : artLine)
    v = root.AddImage();
}

Vector3 HeartMonitorHud::Color(float value, float rest, float audible,
                               float maximum) {
  audible = std::clamp(audible, rest + 1, maximum - 1);
  if (value <= audible)
    return Mix(Calm, Audible, std::clamp((value - rest) / (audible - rest), 0.f, 1.f));
  return Mix(Audible, Peak, std::clamp((value - audible) / (maximum - audible), 0.f, 1.f));
}

// 박동 뒤 지난 시간(초)으로 정한 파형. 박동 모양의 폭은 BPM과 상관없이 같고,
// BPM이 오르면 박동 사이의 평평한 구간만 짧아진다. 위로 솟음 → 아래로 꺼짐
// → 작은 혹 → 평평.
float HeartMonitorHud::Wave(float t) {
  if (t < .05f)
    return t / .05f;
  if (t < .12f)
    return 1 - (t - .05f) / .07f * 2.2f;
  if (t < .17f)
    return -1.2f + (t - .12f) / .05f * 1.45f;
  if (t < .22f)
    return .25f - (t - .17f) / .05f * .25f;
  return 0;
}

void HeartMonitorHud::Push(float value) {
  samples[head] = value;
  head = (head + 1) % Columns;
}

void HeartMonitorHud::Step(float value, float time) {
  if (std::isfinite(value) && value > 1)
    bpm = value;
  if (previousTime < 0 || time < previousTime) {
    samples.fill(0);
    head = 0;
    sinceBeat = carry = 0;
    previousTime = time;
    return;
  }
  constexpr float step = Window / Columns;
  // 오래 멈췄다 돌아와도 한 화면 분량만 새로 채운다.
  carry = (std::min)(carry + (time - previousTime), Window);
  previousTime = time;
  for (; carry >= step; carry -= step) {
    sinceBeat += step;
    const float period = 60 / bpm;
    if (sinceBeat >= period)
      sinceBeat = std::fmod(sinceBeat, period);
    Push(Wave(sinceBeat));
  }
}

void HeartMonitorHud::Draw(HudRoot &root, Vector2 anchor, Vector2 p,
                           float rest, float audible, float maximum) {
  DrawArt(root, anchor, p, Color(bpm, rest, audible, maximum), bpm > audible);
}

void HeartMonitorHud::DrawArt(HudRoot &root, Vector2 anchor, Vector2 p,
                              const Vector3 &color, bool showDanger) {
  using namespace BabyDollHudStyle;
  static_assert(ArtColumns == int(HeartWaveW), "심전도 열 수는 칸 폭과 같아야 한다");
  root.Set(plate, HeartPlateImage(), p, {Width, Height}, anchor);
  char text[16];
  std::snprintf(text, sizeof(text), "%.0f", bpm);
  root.Set(artNumber, text, {p.x + HeartNumberX, p.y + HeartNumberY}, anchor, {}, 1, color);
  root.Set(artUnit, "BPM", {p.x + HeartUnitX, p.y + HeartUnitY}, anchor, {}, 1, HeartUnitColor);
  root.Set(danger, HeartDangerImage(), {p.x + HeartDangerX, p.y + HeartDangerY},
           {HeartDangerW, HeartDangerH}, anchor, showDanger ? 1.f : 0.f);

  // 표본 Columns개(1초)를 ArtColumns열로 줄인다. 열마다 덮는 표본의 가장 높은·낮은
  // 값과 앞 열의 마지막 값까지 세로로 이어 솟음이 빠지지 않게 한다. 같은 막대를
  // 검은색으로 테두리만큼 넓게 한 번 더 깔아 시안의 검은 테두리를 만든다.
  const float left = p.x + HeartWaveX,
              base = p.y + HeartWaveY + HeartWaveBaseline;
  float previous = samples[head];
  for (int i = 0; i < ArtColumns; ++i) {
    const int from = i * Columns / ArtColumns,
              to = (std::max)(from + 1, (i + 1) * Columns / ArtColumns);
    float hi = previous, lo = previous;
    for (int k = from; k < to; ++k) {
      const float q = samples[(head + k) % Columns];
      hi = (std::max)(hi, q);
      lo = (std::min)(lo, q);
      previous = q;
    }
    const float top = base - hi * HeartWaveAmplitude - HeartWaveStroke * .5f,
                height = (hi - lo) * HeartWaveAmplitude + HeartWaveStroke;
    const float o = HeartWaveOutline;
    root.Set(artOutline[i], "", {left + i - o, top - o}, {1.2f + 2 * o, height + 2 * o},
             anchor, 1, HeartOutlineColor);
    root.Set(artLine[i], "", {left + i, top}, {1.2f, height}, anchor, 1, color);
  }
}
} // namespace BabyDoll
