#pragma once
#include "../Common/WidgetScreen.h"
#include "MenuParts.h"
class CanvasPanel;
class CanvasPanelSlot;
class TextBlock;
class World;
namespace BabyDoll::WidgetLogic {
// 시작 메뉴와 클리어 화면 맨 위에서 만든 사람 이름을 오른쪽에서 왼쪽으로 흘린다(WBP_Credits).
// 이름 글자는 위젯 파일의 Credits_Text 그대로다. 메인 스레드에서 쓰고, World가 사라지기 전에 Hide를 부른다.
class CreditsView {
public:
  CreditsView();
  ~CreditsView();
  CreditsView(const CreditsView &) = delete;
  CreditsView &operator=(const CreditsView &) = delete;

  // world 위젯 층 맨 위에 띄우고 elapsed(초)만큼 흘린다. 새로 띄웠으면 가운데에서 다시
  // 시작한다. fade는 화면 전체 투명도. 위젯 파일을 못 읽거나 칸이 빠졌으면 false.
  bool Show(World *world, float fade, float elapsed);
  void Hide();

private:
  bool Bind();
  WidgetScreen screen;
  CanvasPanel *band = nullptr;
  TextBlock *text = nullptr;
  MenuParts::Placed textPlace;
  // text의 복사본. 왼쪽 끝에서 가려지는 부분을 오른쪽 끝에 이어 보인다.
  // Bind에서 만들어 band가 소유하고, 위젯 파일에는 없다.
  TextBlock *wrap = nullptr;
  CanvasPanelSlot *wrapSlot = nullptr;
  bool bound = false, bindFailed = false;
  // 가운데 시작 위치에서 왼쪽으로 간 거리(위젯 단위). 한 바퀴 길이로 나눈 나머지만 둔다.
  float travelled = 0;
};
} // namespace BabyDoll::WidgetLogic
