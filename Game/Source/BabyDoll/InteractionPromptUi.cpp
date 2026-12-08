#include "InteractionPromptUi.h"
#include "HudRoot.h"
#include "HudStyle.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <array>
#include <cmath>
struct InteractionPromptUi::Impl {
  BabyDoll::HudRoot root;
  struct Line {
    BabyDoll::HudRoot::Panel panel;
    BabyDoll::HudRoot::Image key;
    BabyDoll::HudRoot::Text text;
  };
  std::array<Line, 2> lines;
  std::array<BabyDoll::HudRoot::Image, 32> ring;
  Impl() {
    for (auto &l : lines) {
      l.panel = root.AddPanel();
      l.key = root.AddImage();
      l.text = root.AddText();
    }
    for (auto &r : ring)
      r = root.AddImage();
  }
  void Place(Line &l, Key key, const std::string &action, bool shown,
             bool active, float y, float scale, float shake) {
    using namespace BabyDollHudStyle;
    l.text.view->SetFontSize(Body * scale);
    l.text.view->SetText(action);
    l.text.view->Prepass(1);
    float width = l.text.view->GetDesiredSize().x + 96;
    Vector2 p{960 - width * .5f + shake, y};
    root.Set(l.panel, p, {width, 64}, shown ? .68f : 0, {.025f, .025f, .025f});
    auto path = KeyImage(key);
    root.Set(l.key, path, {p.x + 12, p.y + 8}, {48, 48}, {},
             shown && !path.empty() ? 1.f : 0.f, active ? White : Gray);
    root.Set(l.text,
             path.empty() ? InteractionPromptUi::LineText(key, action) : action,
             {p.x + 76, p.y + 12}, {}, {}, shown ? 1.f : 0.f,
             active ? White : Gray);
  }
};
InteractionPromptUi::InteractionPromptUi() = default;
InteractionPromptUi::~InteractionPromptUi() = default;
std::string InteractionPromptUi::KeyLabel(Key key) {
  if (key >= Key::A && key <= Key::Z) {
    return std::string(1, static_cast<char>('A' + (static_cast<int>(key) -
                                                   static_cast<int>(Key::A))));
  }
  if (key >= Key::Number0 && key <= Key::Number9) {
    return std::string(
        1, static_cast<char>(
               '0' + (static_cast<int>(key) - static_cast<int>(Key::Number0))));
  }
  switch (key) {
  case Key::Space:
    return "Space";
  case Key::Enter:
    return "Enter";
  case Key::Escape:
    return "Esc";
  case Key::Tab:
    return "Tab";
  case Key::Shift:
    return "Shift";
  case Key::Control:
    return "Ctrl";
  case Key::Alt:
    return "Alt";
  case Key::Up:
    return "↑";
  case Key::Down:
    return "↓";
  case Key::Left:
    return "←";
  case Key::Right:
    return "→";
  case Key::MouseLeft:
    return "좌클릭";
  case Key::MouseRight:
    return "우클릭";
  case Key::MouseMiddle:
    return "휠 클릭";
  case Key::Period:
    return ".";
  default:
    return "?";
  }
}

std::string InteractionPromptUi::LineText(Key key, const std::string &action) {
  return "[ " + KeyLabel(key) + " ] " +
         (action.empty() ? std::string("상호작용") : action);
}

void InteractionPromptUi::Update(World *world,
                                 const InteractionPromptState &s) {
  if (!world)
    return;
  if (!impl)
    impl = std::make_unique<Impl>();
  auto &v = *impl;
  v.root.Attach(world);
  float y = s.useItem ? 830.f : 900.f;
  v.Place(v.lines[0], s.interactKey,
          s.interactAction.empty() ? "상호작용" : s.interactAction, s.interact,
          s.interactActive, y, s.interactScale, s.shakeOffset);
  v.Place(v.lines[1], s.useItemKey,
          s.useItemAction.empty() ? "내려놓기" : s.useItemAction, s.useItem,
          true, 900, 1, 0);
  const float progress = std::clamp(s.holdProgress, 0.f, 1.f);
  float width = v.lines[0].text.view->GetDesiredSize().x + 96;
  Vector2 center{960 - width * .5f + 36, y + 32};
  for (int i = 0; i < 32; ++i) {
    float angle = -1.5707963f + i * 6.2831853f / 32;
    v.root.Set(v.ring[i], "",
               {center.x + 30 * std::cos(angle) - 2,
                center.y + 30 * std::sin(angle) - 2},
               {4, 4}, {},
               s.interact && progress > 0 && i < progress * 32 ? 1.f : 0.f);
  }
}
void InteractionPromptUi::Detach() {
  if (impl)
    impl->root.Detach();
}
