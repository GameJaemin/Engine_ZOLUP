#pragma once
#include "../../GameKeyBindings.h"
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector2.h"
#include "MenuFrame.h"
#include "MenuParts.h"
#include <array>
#include <string>
class ImageWidget;
class TextBlock;
class Widget;
class World;
namespace BabyDoll::WidgetLogic {
// 키 매핑 화면(WBP_KeyMapping): 동작마다 키캡, 고른 줄, 키 입력 대기, 초기화 버튼.
class KeyMappingView {
public:
  KeyMappingView();
  ~KeyMappingView();
  KeyMappingView(const KeyMappingView &) = delete;
  KeyMappingView &operator=(const KeyMappingView &) = delete;

  bool Show(World *world, const MenuFrame &frame);
  void Hide();
  // 마지막 배치에서 absolute(뷰포트 픽셀) 아래 동작. 초기화 버튼은
  // GameKeyBindings::Count, 없으면 -1. 카메라 줄은 바꿀 수 없어 고르지 않는다.
  int ActionAt(const Vector2 &absolute) const;
  bool CloseAt(const Vector2 &absolute) const { return chrome.CloseAt(absolute); }

private:
  bool Bind();
  struct KeyRow {
    Widget *panel = nullptr;
    ImageWidget *highlight = nullptr;
    TextBlock *label = nullptr;
    MenuParts::KeyCap cap;
    const SlicedPlate *plates = nullptr;
  };
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  std::array<KeyRow, GameKeyBindings::Count> keys;
  Widget *reset = nullptr;
  ImageWidget *resetHighlight = nullptr;
  TextBlock *resetText = nullptr, *message = nullptr;
  std::string defaultMessage;
  // 묶음 색마다 키캡 그림. capture는 키 입력 대기 칸.
  SlicedPlate p1, p2, solo, capture;
  MenuParts::Chrome chrome;
};
} // namespace BabyDoll::WidgetLogic
