#include "CreditsView.h"

#include "Input/InputState.h"
#include "MenuParts.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <algorithm>

namespace BabyDoll::WidgetLogic {
namespace {
constexpr float FadeSeconds = .18f;
} // namespace

CreditsView::CreditsView()
    : buttonScreen("Game/Content/BabyDoll/UI/WidgetLogic/Menu/WBP_CreditsButton.widget.json"),
      overlay("Game/Content/BabyDoll/UI/WidgetLogic/Menu/WBP_Credits.widget.json") {}
CreditsView::~CreditsView() = default;

bool CreditsView::Bind() {
  if (openButton && closeButton && openLabel && closeLabel)
    return true;
  if (!buttonScreen.Load() || !overlay.Load())
    return false;
  openButton = buttonScreen.Find<Widget>("Credits_Open");
  openLabel = buttonScreen.Find<TextBlock>("Credits_OpenLabel");
  closeButton = overlay.Find<Widget>("Credits_Close");
  closeLabel = overlay.Find<TextBlock>("Credits_CloseLabel");
  return openButton && closeButton && openLabel && closeLabel;
}

void CreditsView::Show(World *world, float fade, float elapsed, const std::optional<Vector2> &cursor) {
  if (!Bind())
    return;

  buttonScreen.Show(world);
  buttonScreen.ResetAlpha(fade);
  const bool hoverOpen = !overlay.Shown() && cursor && Contains(*openButton, *cursor);
  openLabel->SetColor(hoverOpen ? MenuParts::Hover : MenuParts::Body);

  const float step = elapsed / FadeSeconds;
  opacity = std::clamp(opacity + (open ? step : -step), 0.f, 1.f);
  if (!open && opacity == 0.f) {
    overlay.Hide();
    return;
  }

  overlay.Show(world);
  const float eased = opacity * opacity * (3.f - 2.f * opacity);
  overlay.ResetAlpha(fade * eased);
  const bool hoverClose = cursor && Contains(*closeButton, *cursor);
  closeLabel->SetColor(hoverClose ? MenuParts::Hover : MenuParts::Body);
}

void CreditsView::Hide() {
  overlay.Hide();
  buttonScreen.Hide();
  open = false;
  opacity = 0;
}

CreditsView::InputResult CreditsView::HandleInput(const InputState &input,
                                                   const std::optional<Vector2> &cursor) {
  if (!buttonScreen.Shown())
    return InputResult::Unhandled;
  const bool modal = open || overlay.Shown();
  for (const auto &event : input.GetFrameEvents()) {
    if (event.type != KeyEventType::Pressed)
      continue;

    const bool click = event.key == Key::MouseLeft && cursor.has_value();
    if (open && (event.key == Key::Escape ||
                 (click && overlay.Shown() && Contains(*closeButton, *cursor)))) {
      open = false;
      return InputResult::Toggled;
    }
    if (!modal && click && Contains(*openButton, *cursor)) {
      open = true;
      return InputResult::Toggled;
    }
  }

  // Keep the menu behind the credits inactive through the closing fade.
  return modal ? InputResult::Blocked : InputResult::Unhandled;
}
} // namespace BabyDoll::WidgetLogic
