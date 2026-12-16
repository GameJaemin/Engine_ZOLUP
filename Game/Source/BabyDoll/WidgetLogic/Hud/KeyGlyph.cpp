#include "KeyGlyph.h"
#include "../../HudStyle.h"
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector3.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include <algorithm>
namespace BabyDoll::WidgetLogic {
namespace {
// 글자를 줄일 때 칸 위쪽을 이만큼(줄인 크기 × 비율) 내려 보이는 가운데를 지킨다.
// 위젯 파일의 칸 위쪽 + 글자 크기 × 비율 = 보이는 글자 가운데.
// Barlow 대문자 가운데 ≈ 0.65, Noto 한글 가운데 ≈ 0.78(글꼴 위 1.16 − 한글 가운데 0.38).
// 마침표는 줄일 일이 없다.
constexpr float CenterRatio[] = {.65f, 0, .78f};

// 글자 색이 어두운 쪽인가(마우스 그림 고르기). 선형 색 세 값의 평균으로 본다.
bool IsDark(const Vector3 &color) { return color.x + color.y + color.z < 1.5f; }

// ASCII 밖 글자(한글·화살표)가 있으면 true. 메뉴 키캡(MenuParts::NeedsWideFont)과 같은 규칙이다.
bool NeedsWideFont(const std::string &text) {
  return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}
} // namespace

bool KeyGlyph::Bind(WidgetScreen &screen, const std::string &name) {
  static constexpr const char *Suffixes[Kinds] = {"", "Dot", "Wide"};
  bool found = true;
  for (int k = 0; k < Kinds; ++k) {
    Slot &s = slots[k];
    s.text = screen.Find<TextBlock>(name + Suffixes[k]);
    s.slot = s.text ? dynamic_cast<CanvasPanelSlot *>(s.text->GetSlot()) : nullptr;
    if (!s.slot) {
      found = false;
      continue;
    }
    s.left = s.slot->GetOffsets().left;
    s.top = s.slot->GetOffsets().top;
    s.size = s.text->GetFontSize();
  }
  icon = screen.Find<ImageWidget>(name + "Icon");
  iconSlot = icon ? dynamic_cast<CanvasPanelSlot *>(icon->GetSlot()) : nullptr;
  if (iconSlot)
    iconLeft = iconSlot->GetOffsets().left;
  found = iconSlot && found;
  if (slots[Letter].text)
    darkIcon = IsDark(slots[Letter].text->GetColor());
  hasName = false;
  shift = 0;
  return found;
}

void KeyGlyph::Set(const std::string &keyName, float maxWidth, float minSize) {
  if (hasName && keyName == shownName)
    return;
  hasName = true;
  shownName = keyName;
  if (const char *dark = BabyDollHudStyle::MouseKeyIcon(keyName, true)) {
    shownKind = Icon;
    iconDark = LoadSprite(dark);
    iconLight = LoadSprite(BabyDollHudStyle::MouseKeyIcon(keyName, false));
    icon->SetSprite(darkIcon ? iconDark : iconLight);
    return;
  }
  shownKind = keyName == "." ? Dot : NeedsWideFont(keyName) ? Wide : Letter;
  Slot &s = slots[shownKind];
  // 마침표 칸은 위젯 파일 글자(".") 그대로 쓴다.
  if (shownKind != Dot)
    s.text->SetText(keyName);
  s.text->SetFontSize(s.size);
  float size = s.size;
  if (const float width = TextWidth(*s.text); width > maxWidth) {
    size = (std::max)(minSize, s.size * maxWidth / width);
    s.text->SetFontSize(size);
  }
  auto offsets = s.slot->GetOffsets();
  offsets.top = s.top + CenterRatio[shownKind] * (s.size - size);
  s.slot->SetOffsets(offsets);
}

void KeyGlyph::SetAlpha(float alpha) {
  for (int k = 0; k < Kinds; ++k)
    slots[k].text->SetAlpha(k == shownKind ? alpha : 0.f);
  icon->SetAlpha(shownKind == Icon ? alpha : 0.f);
}

void KeyGlyph::SetColor(const Vector3 &color) {
  if (shownKind != Icon) {
    slots[shownKind].text->SetColor(color);
    return;
  }
  if (const bool dark = IsDark(color); dark != darkIcon) {
    darkIcon = dark;
    icon->SetSprite(dark ? iconDark : iconLight);
  }
}

void KeyGlyph::SetShift(float dx) {
  if (dx == shift)
    return;
  shift = dx;
  for (Slot &s : slots) {
    auto offsets = s.slot->GetOffsets();
    offsets.left = s.left + dx;
    s.slot->SetOffsets(offsets);
  }
  auto offsets = iconSlot->GetOffsets();
  offsets.left = iconLeft + dx;
  iconSlot->SetOffsets(offsets);
}
} // namespace BabyDoll::WidgetLogic
