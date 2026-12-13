#pragma once
#include "HudRoot.h"
#include <array>
namespace BabyDoll {
// UI 기획서 v1 7쪽 심박 표시: 오른쪽 아래 280×110 패널. 위쪽에 BPM 숫자(56px)와
// "BPM"(20px), 아래에 패널 폭의 심전도. 숫자·글자·심전도 모두 72 초록 → 100 주황
// → 150 빨강으로 색이 섞인다. 숨어 있을 때도 위치·크기는 같다.
// 표시만 한다: 심박·청각·AI 값을 바꾸지 않는다.
class HeartMonitorHud {
public:
  // 위젯은 만든 순서대로 겹치므로, 소유자가 원하는 그리기 순서에서 부른다.
  void Build(HudRoot &root);
  // simulationTime이 멈추면(일시정지) 파형도 멈춘다. 시간이 되돌아가면 비운다.
  void Step(float bpm, float simulationTime);
  // anchor: 화면 앵커 점(0~1), topLeft: 앵커에서 패널 왼쪽 위까지의 거리.
  // rest / audible / maximum: 초록 · 주황 · 빨강 기준 BPM (config 값).
  void Draw(HudRoot &root, Vector2 anchor, Vector2 topLeft, float rest,
            float audible, float maximum);
  static Vector3 Color(float bpm, float rest, float audible, float maximum);

  static constexpr float Width = 280, Height = 110;

private:
  // 심전도 한 열이 1px. 패널 좌우 여백 16을 뺀 폭이다.
  static constexpr int Columns = 248;
  // 화면에 보이는 시간(초). 72 BPM이면 박동 하나 남짓이 보인다.
  static constexpr float Window = 1.0f;
  static float Wave(float sinceBeat);
  void Push(float value);

  HudRoot::Image background;
  std::array<HudRoot::Image, 4> border;
  HudRoot::Text number, label;
  std::array<HudRoot::Image, Columns> columns;
  std::array<float, Columns> samples{};
  int head = 0; // 가장 오래된 표본의 위치
  float bpm = 72, sinceBeat = 0, carry = 0, previousTime = -1;
};
} // namespace BabyDoll
