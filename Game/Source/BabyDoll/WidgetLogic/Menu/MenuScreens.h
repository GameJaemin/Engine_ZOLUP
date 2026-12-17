#pragma once
#include "Core/Math/Vector2.h"
#include "CreditsView.h"
#include "GuideView.h"
#include "KeyMappingView.h"
#include "MenuFrame.h"
#include "MenuListView.h"
#include "SettingsView.h"
#include <optional>
class World;
class InputState;
namespace BabyDoll::WidgetLogic {
// 위젯 파일로 만든 메뉴 화면들(시작 · Esc · 클리어 · 설정 · 키 매핑 · 조작 가이드).
// frame.page 화면 하나만 띄운다. 무엇을 고르고 어떻게 바꿀지는 지금 메뉴 코드
// (BabyDollWidgetMenus.cpp, SettingsMenu, KeyBindingMenu)가 그대로 정하고,
// 여기는 그 상태를 보여 주고 마우스가 어느 칸 위인지 알려 준다.
// 메인 스레드에서 쓰고, World가 사라지기 전에 Hide를 부른다.
class MenuScreens {
public:
  MenuScreens();
  ~MenuScreens();
  MenuScreens(const MenuScreens &) = delete;
  MenuScreens &operator=(const MenuScreens &) = delete;

  // frame.page 화면을 띄우고 나머지는 내린다. 새 화면으로 그렸으면 true다.
  // page가 None이거나 위젯 파일을 못 읽었으면 false이고, 그때는 부른 쪽이
  // 옛 화면을 그린다.
  bool Update(World *world, const MenuFrame &frame, float elapsed, const std::optional<Vector2> &cursor);
  void Hide();
  CreditsView::InputResult HandleCreditsInput(const InputState &input, const std::optional<Vector2> &cursor);
  // 지난 Update에서 띄운 화면. 판정은 그 화면의 마지막 배치로 한다.
  MenuPage Shown() const { return shown; }
  // 지난 Update에서 화면이 바뀌어 새 위젯이 맨 위에 붙었다.
  bool JustShown() const { return justShown; }
  // 지난 Update에서 그린 값. 메뉴를 닫은 뒤 흐려지는 동안 그대로 다시 쓴다.
  const MenuFrame &Last() const { return last; }

  // absolute는 뷰포트 픽셀(InputState::GetMousePosition). 그 화면이 떠 있지
  // 않거나 칸 밖이면 -1 / nullopt / false.
  int MenuRowAt(const Vector2 &absolute, int count) const;
  int SettingsTabAt(const Vector2 &absolute) const;
  int SettingsRowAt(const Vector2 &absolute, int count) const;
  std::optional<float> SettingsSliderAt(const Vector2 &absolute, int row) const;
  // 키 매핑 화면의 동작(GameKeyBindings::Action, 초기화 버튼은 Count).
  int KeyActionAt(const Vector2 &absolute) const;
  // "Esc 닫기" 칸. 누르면 Esc와 같다.
  bool CloseAt(const Vector2 &absolute) const;

private:
  MenuListView title, esc, clear;
  SettingsView settings;
  KeyMappingView keyMapping;
  GuideView guide;
  CreditsView credits;
  MenuPage shown = MenuPage::None;
  bool justShown = false;
  MenuFrame last;
};
} // namespace BabyDoll::WidgetLogic
