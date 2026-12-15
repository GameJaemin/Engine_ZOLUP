#include "SettingsView.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/Geometry.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <algorithm>
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define MENU_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Menu/"
#define MENU_TEX MENU_DIR "Textures/"
constexpr const char *WidgetPath = MENU_DIR "WBP_Settings.widget.json";
constexpr const char *TabOnPath = MENU_TEX "Tab_On.png", *TabOffPath = MENU_TEX "Tab_Off.png",
                     *RowFirstPath = MENU_TEX "Row_First.png",
                     *RowMiddlePath = MENU_TEX "Row_Middle.png",
                     *RowLastPath = MENU_TEX "Row_Last.png";
// 위젯 파일의 견본은 조작 탭(8줄)이다. 안내 줄 간격을 여기서 잰다.
constexpr int SampleRows = 8;
// 값 글자 오른쪽에 화살표(›)가 들어갈 자리. 아트 "창 크기 유지" 칸(173)에 맞춘 값.
constexpr float ArrowRoom = 30;
} // namespace

SettingsView::SettingsView() : screen(WidgetPath) {}
SettingsView::~SettingsView() = default;

bool SettingsView::Bind() {
  using MenuParts::Placed;
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  bool found = chrome.Bind(screen, true);
  for (int i = 0; i < TabCount; ++i) {
    const std::string name = "Tab" + std::to_string(i + 1);
    auto &tab = tabs[i];
    tab.panel = screen.Find<Widget>(name);
    tab.plate = screen.Find<ImageWidget>(name + "_Plate");
    tab.text = screen.Find<TextBlock>(name + "_Text");
    found = tab.panel && tab.plate && tab.text && found;
  }
  for (int i = 0; i < RowCount; ++i) {
    const std::string name = "Row" + std::to_string(i + 1);
    auto &row = rows[i];
    row.panel = screen.Find<Widget>(name);
    row.plate = screen.Find<ImageWidget>(name + "_Plate");
    row.highlight = screen.Find<ImageWidget>(name + "_Highlight");
    row.label = screen.Find<TextBlock>(name + "_Label");
    row.valuePlate = screen.Find<ImageWidget>(name + "_ValuePlate");
    row.valueText = screen.Find<TextBlock>(name + "_ValueText");
    row.valueArrow = screen.Find<TextBlock>(name + "_ValueArrow");
    row.track = screen.Find<ImageWidget>(name + "_SliderTrack");
    row.fill = screen.Find<ImageWidget>(name + "_SliderFill");
    row.handle = screen.Find<ImageWidget>(name + "_SliderHandle");
    row.sliderValue = screen.Find<TextBlock>(name + "_SliderValue");
    found = row.place.Bind(row.panel) && row.value.Bind(screen.Find<Widget>(name + "_Value")) &&
            row.valueTextPlace.Bind(row.valueText) && row.trackPlace.Bind(row.track) &&
            row.fillPlace.Bind(row.fill) && row.handlePlace.Bind(row.handle) && row.plate &&
            row.highlight && row.label && row.valuePlate && row.valueArrow &&
            row.sliderValue && found;
  }
  messageText = screen.Find<TextBlock>("Message");
  Placed pane;
  found = message.Bind(messageText) && pane.Bind(screen.Find<Widget>("Pane")) && found;
  if (found) {
    paneTop = pane.art.top;
    const float rowStep = rows[1].place.art.top - rows[0].place.art.top;
    messageGap = message.art.top - (paneTop + SampleRows * rowStep);
  }
  tabOn = LoadSprite(TabOnPath);
  tabOff = LoadSprite(TabOffPath);
  rowFirst = LoadSprite(RowFirstPath);
  rowMiddle = LoadSprite(RowMiddlePath);
  rowLast = LoadSprite(RowLastPath);
  found = values.Load({{132.f, MENU_TEX "Value_132.png"},
                       {154.f, MENU_TEX "Value_154.png"},
                       {173.f, MENU_TEX "Value_173.png"},
                       {328.f, MENU_TEX "Value_328.png"}}) &&
          tabOn && tabOff && rowFirst && rowMiddle && rowLast && found;
  bound = found;
  bindFailed = !found;
  return bound;
}
#undef MENU_TEX
#undef MENU_DIR

void SettingsView::ShowRow(int index, const SettingsRowFrame *data, int count, bool chosen,
                           float fade) {
  using namespace MenuParts;
  using Kind = SettingsRowFrame::Kind;
  auto &row = rows[index];
  const auto hideValue = [&] {
    row.valuePlate->SetAlpha(0);
    row.valueText->SetAlpha(0);
    row.valueArrow->SetAlpha(0);
  };
  const auto hideSlider = [&] {
    row.track->SetAlpha(0);
    row.fill->SetAlpha(0);
    row.handle->SetAlpha(0);
    row.sliderValue->SetAlpha(0);
  };
  if (!data) {
    row.plate->SetAlpha(0);
    row.highlight->SetAlpha(0);
    row.label->SetAlpha(0);
    hideValue();
    hideSlider();
    return;
  }
  // 줄 판은 위아래 끝만 둥글다.
  row.plate->SetSprite(index == 0 ? rowFirst : index == count - 1 ? rowLast : rowMiddle);
  row.plate->SetAlpha(fade);
  row.highlight->SetAlpha(chosen ? fade : 0.f);
  row.label->SetText(data->label);
  row.label->SetColor(chosen ? Hover : Body);
  row.label->SetAlpha(fade);
  if (data->kind == Kind::Slider) {
    hideValue();
    const float t = std::clamp(data->slider, 0.f, 1.f);
    // 채움은 홈 왼쪽부터 t만큼, 손잡이는 채움 끝에 가운데를 둔다.
    const float width = row.trackPlace.art.right;
    Margin fill = row.fillPlace.art, handle = row.handlePlace.art;
    fill.right = t * width;
    handle.left = t * width - handle.right * .5f;
    row.fillPlace.slot->SetOffsets(fill);
    row.handlePlace.slot->SetOffsets(handle);
    row.track->SetAlpha(fade);
    row.fill->SetAlpha(fade);
    row.handle->SetAlpha(fade);
    row.sliderValue->SetText(data->value);
    row.sliderValue->SetAlpha(fade);
    return;
  }
  hideSlider();
  row.valueText->SetText(data->value);
  row.valueText->SetColor(data->warning ? Warning : data->accent ? Accent : Body);
  row.valueText->SetAlpha(fade);
  const float textWidth = TextWidth(*row.valueText);
  const float pad = row.valueTextPlace.art.left;
  const bool centered = data->kind == Kind::Reset;
  const float needed = centered ? textWidth + pad * 2 : pad + textWidth + ArrowRoom;
  const auto &plate = values.Pick(needed);
  const float width = (std::max)(plate.width, needed);
  row.valuePlate->SetSprite(plate.sprite);
  row.valuePlate->SetAlpha(fade);
  // 값 칸은 오른쪽 끝(alignment 1)에 붙어 있어 폭만 바꾸면 왼쪽으로 늘어난다.
  Margin value = row.value.art;
  value.right = width;
  row.value.slot->SetOffsets(value);
  Margin text = row.valueTextPlace.art;
  text.left = centered ? (width - textWidth) * .5f : pad;
  row.valueTextPlace.slot->SetOffsets(text);
  row.valueArrow->SetAlpha(centered ? 0.f : fade);
}

bool SettingsView::Show(World *world, const MenuFrame &frame) {
  using namespace MenuParts;
  if (!Bind())
    return false;
  screen.Show(world);
  const float fade = frame.fade;
  screen.ResetAlpha(fade);
  for (int i = 0; i < TabCount; ++i) {
    const bool active = i == frame.tab;
    tabs[i].plate->SetSprite(active ? tabOn : tabOff);
    tabs[i].text->SetColor(active ? (frame.tabFocused ? Hover : Accent) : Body);
  }
  const int count = (std::min)(int(frame.settingsRows.size()), RowCount);
  for (int i = 0; i < RowCount; ++i)
    ShowRow(i, i < count ? &frame.settingsRows[i] : nullptr, count,
            i == frame.settingsSelected, fade);
  const std::string text = frame.notice.value_or("");
  messageText->SetText(text);
  if (text.empty())
    messageText->SetAlpha(0);
  const float rowStep = rows[1].place.art.top - rows[0].place.art.top;
  Margin offsets = message.art;
  offsets.top = paneTop + float(count) * rowStep + messageGap;
  message.slot->SetOffsets(offsets);
  chrome.Apply(frame.hint);
  return true;
}

void SettingsView::Hide() { screen.Hide(); }

int SettingsView::TabAt(const Vector2 &absolute) const {
  if (!bound || !screen.Shown())
    return -1;
  for (int i = 0; i < TabCount; ++i)
    if (Contains(*tabs[i].panel, absolute))
      return i;
  return -1;
}

int SettingsView::RowAt(const Vector2 &absolute, int count) const {
  if (!bound || !screen.Shown())
    return -1;
  for (int i = 0; i < (std::min)(count, RowCount); ++i)
    if (Contains(*rows[i].panel, absolute))
      return i;
  return -1;
}

std::optional<float> SettingsView::SliderAt(const Vector2 &absolute, int row) const {
  if (!bound || !screen.Shown() || row < 0 || row >= RowCount)
    return std::nullopt;
  const auto &track = *rows[row].track;
  const auto local = LocalPoint(track, absolute, {12, 16});
  const float width = track.GetCachedGeometry().GetLocalSize().x;
  if (!local || width <= 0)
    return std::nullopt;
  return std::clamp(local->x / width, 0.f, 1.f);
}
} // namespace BabyDoll::WidgetLogic
