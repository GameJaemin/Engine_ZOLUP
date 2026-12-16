#include "MenuParts.h"
#include "../../HudStyle.h"
#include "Texture/Sprite.h"
#include "Texture/Texture2D.h"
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
                  const std::string &textName, const std::string &labelName,
                  const std::string &iconName) {
  panel = screen.Find<Widget>(panelName);
  plate = screen.Find<ImageWidget>(plateName);
  text = screen.Find<TextBlock>(textName);
  label = screen.Find<TextBlock>(labelName);
  icon = screen.Find<ImageWidget>(iconName);
  if (!place.Bind(panel) || !plate || !text || !label || !iconPlace.Bind(icon))
    return false;
  shownIcon.clear();
  textColor = text->GetColor();
  labelColor = label->GetColor();
  return true;
}

float KeyCap::Set(const std::string &name, const SlicedPlate &plateArt, float fade,
                  const Vector3 *color, const char *iconPath) {
  if (!iconPath)
    iconPath = BabyDollHudStyle::MouseKeyIcon(name, false);
  float needed = 0;
  if (iconPath) {
    text->SetAlpha(0);
    label->SetAlpha(0);
    if (shownIcon != iconPath) {
      shownIcon = iconPath;
      icon->SetSprite(LoadSprite(iconPath));
    }
    icon->SetColor(color ? *color : textColor);
    icon->SetAlpha(fade);
    // 높이는 위젯 파일 값 그대로, 폭은 그림 비율(아틀라스 칸이면 그 칸의 비율)대로.
    Margin box = iconPlace.art;
    if (const auto &sprite = icon->GetSprite(); sprite && sprite->GetTexture()) {
      const float w = sprite->GetTexture()->GetWidth() * sprite->GetUvSize().x,
                  h = sprite->GetTexture()->GetHeight() * sprite->GetUvSize().y;
      if (h > 0)
        box.right = box.bottom * w / h;
    }
    iconPlace.slot->SetOffsets(box);
    needed = box.right + Padding;
  } else {
    icon->SetAlpha(0);
    const bool wide = NeedsWideFont(name);
    TextBlock &shown = wide ? *label : *text;
    (wide ? *text : *label).SetAlpha(0);
    shown.SetText(name);
    shown.SetColor(color ? *color : wide ? labelColor : textColor);
    shown.SetAlpha(fade);
    needed = TextWidth(shown) + Padding;
  }
  const float width = plateArt.Apply(*plate, needed);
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
  icon->SetAlpha(0);
}

bool NeedsWideFont(const std::string &text) {
  return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}
} // namespace BabyDoll::WidgetLogic::MenuParts
