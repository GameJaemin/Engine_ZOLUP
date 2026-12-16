#pragma once
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector2.h"
#include "MenuFrame.h"
#include "MenuParts.h"
#include <array>
class TextBlock;
class World;
namespace BabyDoll::WidgetLogic {
// 조작 가이드 화면(WBP_Guide): 5줄, 줄마다 키캡 1~4개와 설명.
class GuideView {
public:
  GuideView();
  ~GuideView();
  GuideView(const GuideView &) = delete;
  GuideView &operator=(const GuideView &) = delete;

  bool Show(World *world, const MenuFrame &frame);
  void Hide();
  bool CloseAt(const Vector2 &absolute) const { return chrome.CloseAt(absolute); }

private:
  bool Bind();
  static constexpr int LineCount = 5, KeysPerLine = 4;
  struct Line {
    std::array<MenuParts::KeyCap, KeysPerLine> keys;
    TextBlock *text = nullptr;
  };
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  std::array<Line, LineCount> lines;
  // 키캡 사이 간격. 위젯 파일의 Key1·Key2 자리에서 잰다.
  float gap = 10;
  SlicedPlate plates;
  MenuParts::Chrome chrome;
};
} // namespace BabyDoll::WidgetLogic
