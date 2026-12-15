#include "GuideView.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/TextBlock.h"
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define MENU_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Menu/"
#define MENU_TEX MENU_DIR "Textures/"
constexpr const char *WidgetPath = MENU_DIR "WBP_Guide.widget.json";
} // namespace

GuideView::GuideView() : screen(WidgetPath) {}
GuideView::~GuideView() = default;

bool GuideView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  bool found = chrome.Bind(screen, true);
  found = plates.Load({{46.f, MENU_TEX "Key_Guide_46.png"},
                       {54.f, MENU_TEX "Key_Guide_54.png"},
                       {79.f, MENU_TEX "Key_Guide_79.png"},
                       {122.f, MENU_TEX "Key_Guide_122.png"},
                       {140.f, MENU_TEX "Key_Guide_140.png"}}) &&
          found;
  for (int i = 0; i < LineCount; ++i) {
    const std::string line = "Line" + std::to_string(i + 1);
    for (int k = 0; k < KeysPerLine; ++k) {
      const std::string key = line + "_Key" + std::to_string(k + 1);
      found = lines[i].keys[k].Bind(screen, key, key + "_Plate", key + "_Text", key + "_Label") &&
              found;
    }
    lines[i].text = screen.Find<TextBlock>(line + "_Text");
    found = lines[i].text && found;
  }
  if (found) {
    const auto &first = lines[0].keys[0].place.art, &second = lines[0].keys[1].place.art;
    gap = second.left - (first.left + first.right);
  }
  bound = found;
  bindFailed = !found;
  return bound;
}
#undef MENU_TEX
#undef MENU_DIR

bool GuideView::Show(World *world, const MenuFrame &frame) {
  if (!Bind())
    return false;
  screen.Show(world);
  const float fade = frame.fade;
  screen.ResetAlpha(fade);
  for (int i = 0; i < LineCount; ++i) {
    const auto &data = frame.guideLines[i];
    auto &line = lines[i];
    // 키캡을 왼쪽부터 글자 폭대로 늘어놓는다.
    float x = line.keys[0].place.art.left;
    for (int k = 0; k < KeysPerLine; ++k) {
      auto &cap = line.keys[k];
      if (k >= int(data.keys.size())) {
        cap.Hide();
        continue;
      }
      const float width = cap.Set(data.keys[k], plates, fade);
      Margin offsets = cap.place.art;
      offsets.left = x;
      offsets.right = width;
      cap.place.slot->SetOffsets(offsets);
      x += width + gap;
    }
    line.text->SetText(data.text);
  }
  chrome.Apply(frame.hint);
  return true;
}

void GuideView::Hide() { screen.Hide(); }
} // namespace BabyDoll::WidgetLogic
