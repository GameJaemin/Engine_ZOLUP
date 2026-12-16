#pragma once
#include "HudRoot.h"
#include <array>
namespace BabyDoll {
// UI 기획서 v1 7쪽 심박 표시: 오른쪽 아래 280×110 패널. 위쪽에 BPM 숫자(56px)와
// "BPM"(20px), 아래에 패널 폭의 심전도. 숫자·글자·심전도 모두 72 초록 → 100 주황
// → 150 빨강으로 색이 섞인다. 숨어 있을 때도 위치·크기는 같다.
// 2026-12-16부터 기본 모양은 12-14 아트 시안(DesignStudies_20261213 PhotoZone_Threat):
// 판 그림, Barlow 숫자·"BPM", 오른쪽 위 130×44 심전도(검은 테두리), 주황 기준을 넘으면 ⚠.
// 자리 값은 HudStyle의 Heart* 상수. 위 옛 모양은 '옛 HUD 화면'에서만 그린다.
// 표시만 한다: 심박·청각·AI 값을 바꾸지 않는다.
class HeartMonitorHud {
public:
  // 위젯은 만든 순서대로 겹치므로, 소유자가 원하는 그리기 순서에서 부른다.
  void Build(HudRoot &root);
  // simulationTime이 멈추면(일시정지) 파형도 멈춘다. 시간이 되돌아가면 비운다.
  void Step(float bpm, float simulationTime);
  // anchor: 화면 앵커 점(0~1), topLeft: 앵커에서 패널 왼쪽 위까지의 거리.
  // rest / audible / maximum: 초록 · 주황 · 빨강 기준 BPM (config 값).
  // legacy가 false면 12-14 시안 모양(판 그림, Barlow 숫자, 오른쪽 위 작은 심전도, ⚠),
  // true면 개발자 도구 '옛 HUD 화면'용 옛 모양(반투명 상자, 아래 넓은 심전도).
  void Draw(HudRoot &root, Vector2 anchor, Vector2 topLeft, float rest,
            float audible, float maximum, bool legacy = false);
  static Vector3 Color(float bpm, float rest, float audible, float maximum);

  static constexpr float Width = 280, Height = 110;

private:
  // 심전도 한 열이 1px. 패널 좌우 여백 16을 뺀 폭이다.
  static constexpr int Columns = 248;
  // 화면에 보이는 시간(초). 72 BPM이면 박동 하나 남짓이 보인다.
  static constexpr float Window = 1.0f;
  // 시안 심전도 칸의 열 수(칸 폭 HudStyle::HeartWaveW와 같다). 한 열이 표본 여러 개를
  // 덮으므로 그 안의 가장 높은·낮은 값까지 그어 솟음이 빠지지 않게 한다.
  static constexpr int ArtColumns = 130;
  static float Wave(float sinceBeat);
  void Push(float value);
  void DrawLegacy(HudRoot &root, Vector2 anchor, Vector2 p, const Vector3 &color);
  void DrawArt(HudRoot &root, Vector2 anchor, Vector2 p, const Vector3 &color,
               bool showDanger);

  HudRoot::Image background;
  std::array<HudRoot::Image, 4> border;
  HudRoot::Text number, label;
  std::array<HudRoot::Image, Columns> columns;
  // 시안 모양. 판 → 글자·⚠ → 심전도 검은 테두리 → 심전도 선 순서로 겹친다.
  HudRoot::Image plate, danger;
  HudRoot::Text artNumber, artUnit;
  std::array<HudRoot::Image, ArtColumns> artOutline, artLine;
  std::array<float, Columns> samples{};
  int head = 0; // 가장 오래된 표본의 위치
  float bpm = 72, sinceBeat = 0, carry = 0, previousTime = -1;
};
} // namespace BabyDoll
