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
    BabyDoll::HudRoot::Text shadow;
    BabyDoll::HudRoot::Text text;
    BabyDoll::HudRoot::Text subShadow;
    BabyDoll::HudRoot::Text sub;
    Vector2 keyCenter{};
    float keySize = 0;
  };
  std::array<Line, 2> lines;
  BabyDoll::HudRoot::Image dot;
  BabyDoll::HudRoot::Image orbit;
  std::array<BabyDoll::HudRoot::Image, 32> ring;
  Impl() {
    for (auto &l : lines) {
      l.panel = root.AddPanel();
      l.key = root.AddImage();
      l.shadow = root.AddText();
      l.text = root.AddText();
      l.subShadow = root.AddText();
      l.sub = root.AddText();
    }
    dot = root.AddImage();
    orbit = root.AddImage();
    for (auto &r : ring)
      r = root.AddImage();
  }
  struct Look {
    bool shown = false;
    bool active = true;    // false: 잠김(회색 글자, 키 없음)
    bool boxStyle = false; // B안 사각 상자
    std::optional<Vector2> anchor;
    float bottomY = 900;
    float scale = 1;
    float shake = 0;
    float textSize = BabyDollHudStyle::PromptText;
    std::string sub; // 두 번째 줄(작은 글씨). 비어 있으면 한 줄.
  };
  void Place(Line &l, Key key, const std::string &action, const Look &look) {
    using namespace BabyDollHudStyle;
    const auto path = KeyImage(key);
    const bool showKey = look.active;
    const std::string label =
        showKey && path.empty() ? InteractionPromptUi::LineText(key, action)
                                : action;
    for (auto *view : {l.text.view, l.shadow.view}) {
      view->SetFontSize(look.textSize * look.scale);
      view->SetText(label);
      view->Prepass(1);
    }
    for (auto *view : {l.sub.view, l.subShadow.view}) {
      view->SetFontSize(Small);
      view->SetText(look.sub);
      view->Prepass(1);
    }
    const float keySize = PromptKey * look.scale;
    const float pad = look.boxStyle ? 12.f : 0.f;
    const float keyWidth = showKey && !path.empty() ? keySize + 12 : 0;
    const bool twoLines = !look.sub.empty();
    const float textWidth = (std::max)(l.text.view->GetDesiredSize().x,
                                       twoLines ? l.sub.view->GetDesiredSize().x : 0.f);
    const float width = pad * 2 + keyWidth + textWidth;
    const float height = twoLines ? (std::max)(PromptHeight, l.text.view->GetDesiredSize().y +
                                                                 l.sub.view->GetDesiredSize().y + 6)
                                  : PromptHeight;
    Vector2 p;
    if (look.anchor) {
      // 14장: 대상에서 오른쪽으로 PromptOffset 띄우고 세로 가운데를 맞춘다.
      p = {look.anchor->x + PromptOffset, look.anchor->y - height * .5f};
      // 실제 화면 캔버스의 안전 영역 안에 둔다.
      const Vector2 canvas = root.CanvasSize();
      p.x = std::clamp(p.x, SafeSide, (std::max)(SafeSide, canvas.x - SafeSide - width));
      p.y = std::clamp(p.y, SafeTop, (std::max)(SafeTop, canvas.y - SafeBottom - height));
    } else {
      // bottomY는 1080 기준 높이이므로 화면 아래에서의 거리로 바꿔 아래 가운데에 둔다.
      const Vector2 canvas = root.CanvasSize();
      p = {canvas.x * .5f - width * .5f, canvas.y - (1080 - look.bottomY)};
    }
    p.x += look.shake;
    const float alpha = look.shown ? 1.f : 0.f;
    const Vector3 color = look.active ? White : Gray;
    root.Set(l.panel, p, {width, height},
             look.shown && look.boxStyle ? .68f : 0, {.025f, .025f, .025f});
    const float mid = p.y + height * .5f;
    l.keyCenter = {p.x + pad + keySize * .5f, mid};
    l.keySize = keyWidth > 0 ? keySize : 0;
    root.Set(l.key, path, {p.x + pad, mid - keySize * .5f}, {keySize, keySize},
             {}, look.shown && keyWidth > 0 ? 1.f : 0.f, White);
    const float lineGap = 6;
    const float block = l.text.view->GetDesiredSize().y +
                        (twoLines ? l.sub.view->GetDesiredSize().y + lineGap : 0.f);
    const float textX = p.x + pad + keyWidth, textY = mid - block * .5f,
                subY = textY + l.text.view->GetDesiredSize().y + lineGap;
    const bool showSub = look.shown && twoLines;
    root.Set(l.subShadow, look.sub, {textX + 2, subY + 2}, {}, {},
             showSub && !look.boxStyle ? .85f : 0.f, {0, 0, 0});
    root.Set(l.sub, look.sub, {textX, subY}, {}, {}, showSub ? .85f : 0.f, color);
    // A안은 상자가 없으므로 밝은 바닥에서도 읽히게 그림자를 깐다.
    root.Set(l.shadow, label, {textX + 2, textY + 2}, {}, {},
             look.shown && !look.boxStyle ? .85f : 0.f, {0, 0, 0});
    root.Set(l.text, label, {textX, textY}, {}, {}, alpha, color);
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
  using namespace BabyDollHudStyle;
  // 4 m 안 · 사용 범위 밖: 대상 위 작은 흰 점만 (키·글자 없음).
  const bool preview = s.interact && s.interactPreview;
  const bool dot = preview && s.interactAnchor.has_value();
  const Vector2 dotAt = s.interactAnchor.value_or(Vector2{});
  v.root.Set(v.dot, InteractDotImage(),
             {dotAt.x - PromptDot * .5f, dotAt.y - PromptDot * .5f},
             {PromptDot, PromptDot}, {}, dot ? .95f : 0.f, White);
  const bool line = s.interact && !preview;
  Impl::Look main;
  main.shown = line;
  main.active = s.interactActive;
  main.boxStyle = s.boxStyle;
  main.anchor = s.interactAnchor;
  main.bottomY = s.useItem ? 830.f : 900.f;
  main.scale = s.interactScale;
  main.shake = s.shakeOffset;
  main.sub = s.interactSubAction;
  // 숨는 중 안내는 위 32 px · 아래 20 px (16장).
  main.textSize = s.holding ? 32.f : PromptText;
  v.Place(v.lines[0], s.interactKey,
          s.interactAction.empty() ? "상호작용" : s.interactAction, main);
  Impl::Look item;
  item.shown = s.useItem;
  item.boxStyle = s.boxStyle;
  v.Place(v.lines[1], s.useItemKey,
          s.useItemAction.empty() ? "내려놓기" : s.useItemAction, item);
  // 키 둘레 원: 시간 걸리는 동작은 차오르는 게이지, Hold 대상은 얇은 원형 테두리,
  // 누르고 있는 중에는 테두리 위를 점 하나가 끝없이 돈다(15·17장 B안, 1초 한 바퀴).
  const float progress = std::clamp(s.holdProgress, 0.f, 1.f);
  const Vector2 center = v.lines[0].keyCenter;
  const float radius = v.lines[0].keySize * .5f + 8;
  const bool outline = line && (s.hold || s.holding) && progress <= 0;
  for (int i = 0; i < 32; ++i) {
    float angle = -1.5707963f + i * 6.2831853f / 32;
    const float alpha = line && progress > 0 && i < progress * 32 ? 1.f
                        : outline                               ? .4f
                                                                : 0.f;
    v.root.Set(v.ring[i], "",
               {center.x + radius * std::cos(angle) - 1.5f,
                center.y + radius * std::sin(angle) - 1.5f},
               {3, 3}, {}, alpha);
  }
  const float orbitAngle = -1.5707963f + std::fmod(s.holdTime, 1.f) * 6.2831853f;
  v.root.Set(v.orbit, InteractDotImage(),
             {center.x + radius * std::cos(orbitAngle) - 5,
              center.y + radius * std::sin(orbitAngle) - 5},
             {10, 10}, {}, line && s.holding && progress <= 0 ? 1.f : 0.f, White);
}
Vector2 InteractionPromptUi::CanvasSize() const {
  return impl ? impl->root.CanvasSize() : Vector2{1920, 1080};
}
void InteractionPromptUi::Detach() {
  if (impl)
    impl->root.Detach();
}
