#include "MenuParts.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <algorithm>
namespace BabyDoll::WidgetLogic::MenuParts {
bool Placed::Bind(Widget *widget) {
  slot = widget ? dynamic_cast<CanvasPanelSlot *>(widget->GetSlot()) : nullptr;
  if (slot)
    art = slot->GetOffsets();
  return slot != nullptr;
}

bool Chrome::Bind(WidgetScreen &screen, bool hasClose) {
  hint = screen.Find<TextBlock>("ControlHint");
  close = hasClose ? screen.Find<Widget>("Close") : nullptr;
  return hint && (!hasClose || close);
}

void Chrome::Apply(const std::string &hintText) {
  hint->SetText(hintText);
  if (hintText.empty())
    hint->SetAlpha(0);
}

bool Chrome::CloseAt(const Vector2 &absolute) const {
  return close && Contains(*close, absolute);
}

bool KeyCap::Bind(WidgetScreen &screen, const std::string &panelName, const std::string &plateName,
                  const std::string &textName, const std::string &labelName) {
  panel = screen.Find<Widget>(panelName);
  plate = screen.Find<ImageWidget>(plateName);
  text = screen.Find<TextBlock>(textName);
  label = screen.Find<TextBlock>(labelName);
  if (!place.Bind(panel) || !plate || !text || !label)
    return false;
  textColor = text->GetColor();
  labelColor = label->GetColor();
  return true;
}

float KeyCap::Set(const std::string &name, const PlateSet &plates, float fade,
                  const Vector3 *color) {
  const bool wide = NeedsWideFont(name);
  TextBlock &shown = wide ? *label : *text;
  (wide ? *text : *label).SetAlpha(0);
  shown.SetText(name);
  shown.SetColor(color ? *color : wide ? labelColor : textColor);
  shown.SetAlpha(fade);
  const float needed = TextWidth(shown) + Padding;
  const auto &picked = plates.Pick(needed);
  const float width = (std::max)(picked.width, needed);
  plate->SetSprite(picked.sprite);
  plate->SetAlpha(fade);
  Margin offsets = place.slot->GetOffsets();
  offsets.right = width;
  place.slot->SetOffsets(offsets);
  return width;
}

void KeyCap::Hide() {
  plate->SetAlpha(0);
  text->SetAlpha(0);
  label->SetAlpha(0);
}

bool NeedsWideFont(const std::string &text) {
  return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}
} // namespace BabyDoll::WidgetLogic::MenuParts
