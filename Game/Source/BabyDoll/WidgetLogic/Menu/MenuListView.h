#pragma once
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector2.h"
#include "MenuFrame.h"
#include "MenuParts.h"
#include <array>
#include <string>
#include <vector>
class ImageWidget;
class TextBlock;
class Widget;
class World;
namespace BabyDoll::WidgetLogic {
// 메뉴 줄이 있는 화면: 시작 메뉴(WBP_Title), Esc 메뉴(WBP_Esc), 클리어(WBP_Clear).
// 줄 글자와 고른 줄, 알림 한 줄, 아래 안내를 맞춘다. 무엇을 고를지는 메인이 정한다.
class MenuListView {
public:
  // rowCount: 위젯의 메뉴 줄 수(Row1~N). hasClose: "Esc 닫기" 칸이 있다.
  // hasControlKeys: 아래 키 줄(ControlKeys, 키캡 6개)이 있다.
  MenuListView(std::string path, int rowCount, bool hasClose, bool hasControlKeys);
  ~MenuListView();
  MenuListView(const MenuListView &) = delete;
  MenuListView &operator=(const MenuListView &) = delete;

  // world 위에 띄우고 frame 값으로 맞춘다. 위젯 파일을 못 읽거나 칸이 빠졌으면 false.
  bool Show(World *world, const MenuFrame &frame);
  void Hide();
  // 마지막 배치에서 absolute(뷰포트 픽셀)가 놓인 줄(0부터, count보다 작다). 없으면 -1.
  int RowAt(const Vector2 &absolute, int count) const;
  bool CloseAt(const Vector2 &absolute) const { return chrome.CloseAt(absolute); }

private:
  bool Bind();
  struct Row {
    Widget *panel = nullptr;
    MenuParts::Placed place;
    ImageWidget *highlight = nullptr;
    TextBlock *text = nullptr;
  };
  WidgetScreen screen;
  int rowCount;
  bool hasClose, hasControlKeys;
  bool bound = false, bindFailed = false;
  std::vector<Row> rows;
  // 알림 한 줄. 줄이 적으면(저장 없는 시작 메뉴) 줄 간격만큼 올린다.
  MenuParts::Placed notice;
  TextBlock *noticeText = nullptr;
  ImageWidget *noticeMarker = nullptr;
  std::string defaultNotice;
  // 아래 키 줄: 키캡 6개를 왼쪽부터 글자 폭대로 늘어놓는다. 판은 1번 P1, 2번 P2, 나머지 가이드 판.
  std::array<MenuParts::KeyCap, 6> keyCaps;
  SlicedPlate keyP1, keyP2, keyCommon;
  float keyGap = 0;
  MenuParts::Chrome chrome;
};
} // namespace BabyDoll::WidgetLogic
