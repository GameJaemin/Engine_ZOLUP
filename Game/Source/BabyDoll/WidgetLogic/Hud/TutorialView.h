#pragma once
#include "../Common/WidgetScreen.h"
#include "KeyGlyph.h"
#include <array>
#include <string>
class World;
namespace BabyDoll::WidgetLogic {
// 초반 조작 안내 위젯(WBP_Tutorial): 발 버튼 위 판에 "번갈아 눌러 걷기"와
// "마우스로 둘러보기". 언제 얼마나 보일지는 TutorialGuide가 정하고, 여기서는
// 알파와 작은 키 글자만 맞춘다. 칸 이름은 위젯 폴더의 SOURCE.md에 있다.
//
// 발 차례 버튼(FootTurnView)처럼 한 번 붙이면 알파로만 숨긴다. 안내가 끝나면
// 부른 쪽이 Hide로 뗀다.
class TutorialView {
public:
  TutorialView();
  ~TutorialView();
  TutorialView(const TutorialView &) = delete;
  TutorialView &operator=(const TutorialView &) = delete;

  // alpha(HUD 페이드 × 안내 알파)로 화면을 맞춘다. keys는 왼발 · 오른발 키 이름
  // (GameKeyBindings::Name). 위젯 파일·그림을 못 읽었으면 false다.
  bool Show(World *world, float alpha, const std::array<std::string, 2> &keys);
  // 지난 Show에서 새로 붙였으면 true. 부른 쪽이 위에 있어야 할 층을 다시 올린다.
  bool JustShown() const { return justShown; }
  // 붙여 둔 채로 모든 칸을 투명하게 한다.
  void Clear();
  // 화면을 뗀다. 붙인 World가 살아 있을 때 부른다.
  void Hide();

private:
  bool Bind();
  WidgetScreen screen;
  bool bound = false, bindFailed = false, justShown = false;
  // 작은 키 글자(WalkLeftGlyph · WalkRightGlyph와 각각의 Dot · Wide 칸).
  std::array<KeyGlyph, 2> glyphs;
};
} // namespace BabyDoll::WidgetLogic
