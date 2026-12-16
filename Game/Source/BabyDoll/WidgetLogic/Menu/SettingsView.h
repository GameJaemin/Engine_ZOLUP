#pragma once
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector2.h"
#include "MenuFrame.h"
#include "MenuParts.h"
#include <array>
#include <memory>
#include <optional>
class ImageWidget;
class Sprite;
class TextBlock;
class Widget;
class World;
namespace BabyDoll::WidgetLogic {
// 설정 화면(WBP_Settings): 탭 4개와 줄 10칸(화면 탭 10줄, 2026-12-16 밝기 추가로 Row10을 더함). 탭마다 줄 내용을 메인이 채운다.
class SettingsView {
public:
  SettingsView();
  ~SettingsView();
  SettingsView(const SettingsView &) = delete;
  SettingsView &operator=(const SettingsView &) = delete;

  bool Show(World *world, const MenuFrame &frame);
  void Hide();
  // 마지막 배치 기준 판정. absolute는 뷰포트 픽셀. 없으면 -1 / nullopt.
  int TabAt(const Vector2 &absolute) const;
  int RowAt(const Vector2 &absolute, int count) const;
  // row 줄 슬라이더 위면 0~1 위치. 홈 위아래로 넉넉히 잡는다.
  std::optional<float> SliderAt(const Vector2 &absolute, int row) const;
  bool CloseAt(const Vector2 &absolute) const { return chrome.CloseAt(absolute); }

private:
  bool Bind();
  void ShowRow(int index, const SettingsRowFrame *row, int count, bool chosen, float fade);
  static constexpr int TabCount = 4, RowCount = 10;
  struct Tab {
    Widget *panel = nullptr;
    ImageWidget *plate = nullptr;
    TextBlock *text = nullptr;
  };
  struct Row {
    Widget *panel = nullptr;
    MenuParts::Placed place;
    ImageWidget *plate = nullptr, *highlight = nullptr;
    TextBlock *label = nullptr;
    // 값 칸: 오른쪽 끝에 붙은 판(폭을 코드가 고른다), 글자, 화살표.
    MenuParts::Placed value, valueTextPlace;
    ImageWidget *valuePlate = nullptr;
    TextBlock *valueText = nullptr, *valueArrow = nullptr;
    // 슬라이더: 홈, 채움, 손잡이, 숫자.
    ImageWidget *track = nullptr, *fill = nullptr, *handle = nullptr;
    MenuParts::Placed trackPlace, fillPlace, handlePlace;
    TextBlock *sliderValue = nullptr;
  };
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  std::array<Tab, TabCount> tabs;
  std::array<Row, RowCount> rows;
  // 안내 한 줄. 줄 수에 맞춰 마지막 줄 아래에 둔다.
  MenuParts::Placed message;
  TextBlock *messageText = nullptr;
  float paneTop = 0, messageGap = 0;
  std::shared_ptr<const Sprite> tabOn, tabOff, rowFirst, rowMiddle, rowLast;
  SlicedPlate values;
  MenuParts::Chrome chrome;
};
} // namespace BabyDoll::WidgetLogic
