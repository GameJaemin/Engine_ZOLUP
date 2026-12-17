#include "MenuScreens.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include "../../HudStyle.h"
#include "../../KeyBindingMenu.h"
#include "../../PlayerUi.h"
#include "../../SettingsMenu.h"
#include "Input/InputState.h"
#include <cstdio>
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define MENU_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Menu/"
// 줄 수는 위젯 파일의 Row1~N이다.
// 시작 메뉴는 저장이 있으면 5줄(계속하기 · 게임 시작 · 저장 지우기 · 설정 · 끝내기), 없으면 3줄.
constexpr int TitleRows = 5, EscRows = 4, ClearRows = 2;
} // namespace

MenuScreens::MenuScreens()
    : title(MENU_DIR "WBP_Title.widget.json", TitleRows, false, true),
      esc(MENU_DIR "WBP_Esc.widget.json", EscRows, true, false),
      clear(MENU_DIR "WBP_Clear.widget.json", ClearRows, false, false) {}
#undef MENU_DIR
MenuScreens::~MenuScreens() = default;

bool MenuScreens::Update(World *world, const MenuFrame &frame, float elapsed, const std::optional<Vector2> &cursor) {
  bool drawn = false;
  const auto update = [&](MenuPage page, auto &view) {
    const bool shownNow = frame.page == page && view.Show(world, frame);
    if (!shownNow)
      view.Hide();
    drawn = drawn || shownNow;
  };
  update(MenuPage::Title, title);
  update(MenuPage::Esc, esc);
  update(MenuPage::Clear, clear);
  update(MenuPage::Settings, settings);
  update(MenuPage::KeyMapping, keyMapping);
  update(MenuPage::Guide, guide);
  const MenuPage now = drawn ? frame.page : MenuPage::None;
  if (now != shown)
    credits.Hide();
  if (now == MenuPage::Title || now == MenuPage::Clear)
    credits.Show(world, frame.fade, elapsed, cursor);
  justShown = now != MenuPage::None && now != shown;
  shown = now;
  if (drawn)
    last = frame;
  return drawn;
}

void MenuScreens::Hide() {
  title.Hide();
  esc.Hide();
  clear.Hide();
  settings.Hide();
  keyMapping.Hide();
  guide.Hide();
  credits.Hide();
  shown = MenuPage::None;
  justShown = false;
}

CreditsView::InputResult MenuScreens::HandleCreditsInput(const InputState &input, const std::optional<Vector2> &cursor) {
  return credits.HandleInput(input, cursor);
}

int MenuScreens::MenuRowAt(const Vector2 &absolute, int count) const {
  switch (shown) {
  case MenuPage::Title: return title.RowAt(absolute, count);
  case MenuPage::Esc: return esc.RowAt(absolute, count);
  case MenuPage::Clear: return clear.RowAt(absolute, count);
  default: return -1;
  }
}

int MenuScreens::SettingsTabAt(const Vector2 &absolute) const {
  return shown == MenuPage::Settings ? settings.TabAt(absolute) : -1;
}

int MenuScreens::SettingsRowAt(const Vector2 &absolute, int count) const {
  return shown == MenuPage::Settings ? settings.RowAt(absolute, count) : -1;
}

std::optional<float> MenuScreens::SettingsSliderAt(const Vector2 &absolute, int row) const {
  return shown == MenuPage::Settings ? settings.SliderAt(absolute, row) : std::nullopt;
}

int MenuScreens::KeyActionAt(const Vector2 &absolute) const {
  return shown == MenuPage::KeyMapping ? keyMapping.ActionAt(absolute) : -1;
}

bool MenuScreens::CloseAt(const Vector2 &absolute) const {
  switch (shown) {
  case MenuPage::Esc: return esc.CloseAt(absolute);
  case MenuPage::Settings: return settings.CloseAt(absolute);
  case MenuPage::KeyMapping: return keyMapping.CloseAt(absolute);
  case MenuPage::Guide: return guide.CloseAt(absolute);
  default: return false;
  }
}
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 메뉴 상태(PlayerUi)에서 이번 프레임 화면 값을 채운다. 무엇을 고르고
// 바꿀지는 HandleWidgetMenu가 그대로 정한다.
void BabyDollApplication::UpdateMenuScreens(const InputState &input, bool menu, float fade,
                                            const std::vector<std::string> &rows, float elapsed) {
  using namespace BabyDoll::WidgetLogic;
  using Bindings = GameKeyBindings;
  auto &ui = *playerUi;
  // 메뉴를 닫은 뒤 흐려지는 동안(시작 메뉴 → 게임)은 마지막 화면을 그대로 흐린다.
  // 게임이 시작되면 시작 화면 조건이 바로 풀려 Esc 메뉴 값으로 바뀌기 때문이다.
  if (!menu && fade > 0 && menuScreens.Shown() != MenuPage::None) {
    MenuFrame last = menuScreens.Last();
    last.fade = fade;
    menuScreens.Update(GetWidgetWorld(), last, elapsed, std::nullopt);
    return;
  }
  const bool fresh = StartScreenOpen(), clear = progress.stage == EscapeStage::Cleared;
  MenuFrame f;
  if (menu || fade > 0)
    f.page = ui.screen == 1   ? MenuPage::Settings
             : ui.screen == 2 ? MenuPage::Guide
             : ui.screen == 3 ? MenuPage::KeyMapping
             : fresh          ? MenuPage::Title
             : clear          ? MenuPage::Clear
                              : MenuPage::Esc;
  f.fade = fade;
  const auto &keys = inputAdapter.keys;
  const auto name = [](Key key) { return Bindings::Name(key); };
  const bool wasd = soloControls && freeMove;
  switch (f.page) {
  case MenuPage::Title:
  case MenuPage::Esc:
  case MenuPage::Clear: {
    f.rows = rows;
    f.selected = ui.selected;
    // 클리어에서는 Esc가 아무 일도 하지 않으므로 안내에서 뺀다.
    f.hint = clear ? "클릭 또는 ↑ ↓ · W / S 선택     Enter · T 결정"
                   : "클릭 또는 ↑ ↓ · W / S 선택     Enter · T 결정     Esc 돌아가기";
    if (f.page == MenuPage::Title) {
      f.notice = std::string(soloControls ? "솔로 · " : "협동 · ") +
                 (wasd ? keys.Movement() : keys.Feet(soloControls) + " 교대 이동") + " · " +
                 name(inputAdapter.Use(soloControls)) + " 상호작용";
      const std::array<Key, 6> icons{wasd ? keys[Bindings::Forward] : keys[Bindings::LeftFoot],
                                     keys.RightFoot(soloControls),
                                     inputAdapter.Use(soloControls),
                                     Key::MouseMiddle,
                                     Key::Escape,
                                     Key::Enter};
      for (int i = 0; i < 6; ++i)
        f.controlKeys[i] = {name(icons[i]), i == 3 ? BabyDollHudStyle::MouseLookIcon() : nullptr,
                            input.IsKeyDown(icons[i])};
      // "저장 지우기"는 두 번 눌러야 지운다. 한 번 누른 뒤에는 안내 줄에 알린다
      // (옛 메뉴는 줄 글자 뒤에 붙였지만 위젯 줄 폭 547에는 안 들어간다).
      if (ui.resetArmed && ui.selected >= 0 && ui.selected < int(rows.size()) &&
          rows[ui.selected] == "저장 지우기")
        f.notice = "한 번 더 누르면 저장된 진행을 지웁니다";
    } else if (f.page == MenuPage::Clear) {
      char text[120];
      std::snprintf(text, sizeof(text), "클리어 시간 %02d:%02d · 잡힌 횟수 %d",
                    int(clearTime) / 60, int(clearTime) % 60, deaths);
      f.notice = text;
    } else if (!scenarioEscMenu) {
      // 위젯 글자("메뉴를 열어도 게임은 계속 진행됩니다")는 게임이 멈추지 않는 Esc 메뉴에만 맞다.
      f.notice = "";
    }
    break;
  }
  case MenuPage::Settings: {
    using SettingsMenu::Item;
    using Kind = SettingsRowFrame::Kind;
    for (const Item item : SettingsMenu::Items(ui.settingsTab)) {
      SettingsRowFrame row;
      row.label = SettingsMenu::Label(item);
      row.value = SettingsMenu::Value(ui, item, godMode, keys.Feet(true));
      if (SettingsMenu::IsSlider(item)) {
        row.kind = Kind::Slider;
        row.slider = SettingsMenu::SliderValue(ui, item);
      } else if (item == Item::KeyMapping || item == Item::Guide) {
        // "변경 ›"의 화살표는 위젯에 따로 있다.
        row.kind = Kind::Link;
        if (const auto at = row.value.rfind(" ›"); at != std::string::npos)
          row.value.erase(at);
      } else if (item == Item::ResetDefaults) {
        row.kind = Kind::Reset;
        row.value = ui.resetArmed ? "한 번 더 누르면 되돌림" : "초기화";
        row.warning = ui.resetArmed;
      }
      row.accent = row.value == "켜짐";
      f.settingsRows.push_back(std::move(row));
    }
    f.tab = ui.settingsTab;
    f.tabFocused = ui.selected == 0;
    f.settingsSelected = ui.selected - 1;
    f.notice = ui.settingsMessage;
    f.hint = (ui.selected == 0
                  ? "← → 탭 바꾸기     ↓ 항목으로     클릭으로도 고를 수 있습니다     Esc 돌아가기"
                  : "← → 값 변경     Enter 결정     ↑ 맨 위에서 탭으로     Esc 돌아가기") +
             std::string(ui.settingsTab == 1
                             ? "\n해상도는 게임 화면 기준 · 창보다 크면 화면에 맞춤"
                             : "");
    break;
  }
  case MenuPage::KeyMapping:
    for (int action = 0; action < Bindings::Count; ++action)
      f.keyNames[action] = name(ui.bindings.values[action]);
    f.keySelected = KeyBindingLayout::Action(ui.selected);
    f.keyCapturing = ui.captureBinding;
    if (!ui.bindingMessage.empty())
      f.notice = ui.bindingMessage;
    f.hint = "클릭 · ↑ ↓ 선택     Enter 변경     Esc 돌아가기\n"
             "Esc / Enter / Tab / Space는 공통 조작 키로 유지됩니다";
    break;
  case MenuPage::Guide: {
    auto &lines = f.guideLines;
    if (wasd)
      lines[0] = {{name(keys[Bindings::Forward]), name(keys[Bindings::Left]),
                   name(keys[Bindings::Back]), name(keys[Bindings::Right])},
                  "방향 이동"};
    else
      lines[0] = {{name(keys[Bindings::LeftFoot]), name(keys.RightFoot(soloControls))},
                  "양발 번갈아 걷기"};
    lines[1] = {{"마우스"}, ui.invertY ? "시야 돌리기 (상하 반전)" : "시야 돌리기"};
    const std::string use = name(inputAdapter.Use(soloControls));
    lines[2] = {{use}, "상호작용 / 아이템 내려놓기"};
    lines[3] = {{use, "누르고 있기"}, "테이블 아래 숨기 · 떼면 나옴"};
    lines[4] = {{"Esc"}, "메뉴 / 열린 화면 닫기"};
    f.hint = "클릭 또는 ↑ ↓ · W / S 선택     Enter · T 결정     Esc 돌아가기";
    break;
  }
  case MenuPage::None:
    break;
  }
  if (toastTime > 0)
    f.notice = toast;
  menuScreens.Update(GetWidgetWorld(), f, elapsed, ui.lastCursor);
  // 새로 띄운 메뉴 화면은 위젯 층 맨 위에 붙으므로, 맵 이동 때 화면을 덮는
  // 어둡게 칸을 다시 그 위로 올린다. 엔딩(To Be Continued)은 검게 된 화면 위에
  // 버튼을 보여야 하므로 어둡게 칸을 메뉴 아래에 그대로 둔다.
  if (menuScreens.JustShown() && !clear) {
    ui.levelFade.Detach();
    ui.levelFade.Attach(GetWidgetWorld());
  }
}
