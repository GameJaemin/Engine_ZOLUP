#include "MenuListView.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <algorithm>
#include <utility>
namespace BabyDoll::WidgetLogic {
MenuListView::MenuListView(std::string path, int count, bool close, bool controlKeys)
    : screen(std::move(path)), rowCount(count), hasClose(close), hasControlKeys(controlKeys) {}
MenuListView::~MenuListView() = default;

bool MenuListView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  // 빠진 칸을 한 번에 모두 로그로 보이도록 끝까지 찾는다.
  bool found = chrome.Bind(screen, hasClose);
  rows.resize(rowCount);
  for (int i = 0; i < rowCount; ++i) {
    const std::string name = "Row" + std::to_string(i + 1);
    auto &row = rows[i];
    row.panel = screen.Find<Widget>(name);
    row.highlight = screen.Find<ImageWidget>(name + "_Highlight");
    row.text = screen.Find<TextBlock>(name + "_Text");
    found = row.place.Bind(row.panel) && row.highlight && row.text && found;
  }
  noticeText = screen.Find<TextBlock>("Notice_Text");
  noticeMarker = screen.Find<ImageWidget>("Notice_Marker");
  found = notice.Bind(screen.Find<Widget>("Notice")) && noticeText && noticeMarker && found;
  if (noticeText)
    defaultNotice = noticeText->GetText();
  if (hasControlKeys)
    for (int i = 0; i < 6; ++i) {
      const std::string name = "ControlKeys_Key" + std::to_string(i + 1);
      keyImages[i] = screen.Find<ImageWidget>(name);
      keyLabels[i] = screen.Find<TextBlock>(name + "_Label");
      found = keyImages[i] && keyLabels[i] && found;
    }
  bound = found;
  bindFailed = !found;
  return bound;
}

std::shared_ptr<const Sprite> MenuListView::KeySprite(const std::string &path) {
  if (path.empty())
    return nullptr;
  auto it = keySprites.find(path);
  if (it == keySprites.end())
    it = keySprites.emplace(path, LoadSprite(path)).first;
  return it->second;
}

bool MenuListView::Show(World *world, const MenuFrame &frame) {
  using namespace MenuParts;
  if (!Bind())
    return false;
  screen.Show(world);
  const float fade = frame.fade;
  screen.ResetAlpha(fade);
  const int count = (std::min)(int(frame.rows.size()), rowCount);
  for (int i = 0; i < rowCount; ++i) {
    auto &row = rows[i];
    if (i >= count) {
      row.highlight->SetAlpha(0);
      row.text->SetAlpha(0);
      continue;
    }
    const bool chosen = i == frame.selected;
    row.text->SetText(frame.rows[i]);
    row.text->SetColor(chosen ? Hover : Body);
    row.highlight->SetAlpha(chosen ? fade : 0.f);
  }
  // 줄이 위젯보다 적으면 알림을 빈 줄만큼 올린다(시작 메뉴: 저장 없으면 3줄).
  const float rowStep = rowCount > 1 ? rows[1].place.art.top - rows[0].place.art.top : 0.f;
  Margin offsets = notice.art;
  offsets.top -= float(rowCount - (std::max)(count, 1)) * rowStep;
  notice.slot->SetOffsets(offsets);
  const std::string &text = frame.notice ? *frame.notice : defaultNotice;
  noticeText->SetText(text);
  if (text.empty()) {
    noticeText->SetAlpha(0);
    noticeMarker->SetAlpha(0);
  }
  if (hasControlKeys)
    for (int i = 0; i < 6; ++i) {
      const auto &key = frame.controlKeys[i];
      const auto sprite = KeySprite(key.image);
      keyImages[i]->SetSprite(sprite);
      keyImages[i]->SetAlpha(sprite ? fade * (key.down ? 1.f : .45f) : 0.f);
      keyLabels[i]->SetText(key.label);
      keyLabels[i]->SetAlpha(sprite ? 0.f : fade);
    }
  chrome.Apply(frame.hint);
  return true;
}

void MenuListView::Hide() { screen.Hide(); }

int MenuListView::RowAt(const Vector2 &absolute, int count) const {
  if (!bound || !screen.Shown())
    return -1;
  for (int i = 0; i < (std::min)(count, rowCount); ++i)
    if (Contains(*rows[i].panel, absolute))
      return i;
  return -1;
}
} // namespace BabyDoll::WidgetLogic
