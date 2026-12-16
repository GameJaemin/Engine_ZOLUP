#pragma once
#include "HudRoot.h"
#include <array>
#include <string>
namespace BabyDoll {
// 라디오 자막 (아트 UI/Radio_Ring_Light_20261215 WBP_Radio_* 견본, 기획서 v5 4.8).
// 흰 글자 + 검은 외곽선 2px(검은 글자 12겹), 줄마다 가운데 정렬, 라디오와 플레이어
// 거리로 글자 크기가 바뀐다(2 m 32px ~ 10 m 18px). 수치는 HudStyle의 Radio* 상수.
// 줄바꿈은 대사 전체를 기준 크기(32px)에서 띄어쓰기 단위로 한 번 나눈다. 그래서 거리가
// 바뀌어도, 타이핑 중이어도 줄 바뀌는 자리는 그대로다(견본처럼 낱말 중간에서 안 끊는다).
// 표시만 한다: 대사·타이핑 시간은 부르는 쪽이 정한다.
class RadioSubtitleHud {
public:
  // 위젯은 만든 순서대로 겹치므로, 소유자가 원하는 그리기 순서에서 부른다.
  void Build(HudRoot &root);
  // text: 대사 전체. shown: 지금까지 타이핑된 글자 수(UTF-8 글자 단위, 띄어쓰기 포함).
  // bottom: 마지막 줄 아래 가운데가 놓일 캔버스 좌표(왼쪽 위 앵커 기준).
  // distance: 라디오와 플레이어 거리(cm). maxLines: 최대 줄 수(MaxLines를 넘으면
  // MaxLines). 넘치면 글자가 나온 줄 가운데 마지막 줄들을 보인다.
  void Draw(HudRoot &root, const std::string &text, size_t shown,
            Vector2 bottom, float distance, int maxLines);
  // 거리(cm)에 맞는 글자 크기(px).
  static float FontSize(float distance);

  static constexpr int MaxLines = 5, StrokeCount = 12;

private:
  struct Line {
    std::array<HudRoot::Text, StrokeCount> strokes;
    HudRoot::Text text;
  };
  std::array<Line, MaxLines> lines;
};
} // namespace BabyDoll
