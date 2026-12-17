#include "InteractionPromptUi.h"
#include "AssetManager.h"
#include "HudRoot.h"
#include "HudStyle.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <array>
#include <cmath>
namespace {
// 휠 클릭에는 아트 키캡에 얹을 그림이 없다(마우스 그림은 왼쪽·오른쪽 버튼뿐, "휠 클릭"은 40px 키캡에
// 안 들어간다). 지금 글자를 그대로 쓴다. 왼쪽·오른쪽 버튼은 아트 키캡 + 마우스 그림이다.
bool NoArtKeycap(Key key) { return key == Key::MouseMiddle; }
// ASCII 밖 글자(한글·화살표)가 있으면 Barlow 대신 본문 글꼴(Noto)로 쓴다. KeyGlyph와 같은 규칙이다.
bool NeedsWideFont(const std::string &text) {
  return std::ranges::any_of(text, [](char c) { return static_cast<unsigned char>(c) >= 0x80; });
}
// 글자 칸 위쪽 + 글자 크기 × 비율 = 보이는 글자 가운데(KeyGlyph와 같은 값).
constexpr float BarlowCenter = .65f, NotoCenter = .78f;
} // namespace
struct InteractionPromptUi::Impl {
  BabyDoll::HudRoot root;
  struct Line {
    BabyDoll::HudRoot::Panel panel;
    BabyDoll::HudRoot::Image key;
    BabyDoll::HudRoot::Image icon; // 마우스 버튼 그림(키 글자 대신)
    BabyDoll::HudRoot::Text glyph;
    BabyDoll::HudRoot::Text shadow;
    BabyDoll::HudRoot::Text text;
    BabyDoll::HudRoot::Text subShadow;
    BabyDoll::HudRoot::Text sub;
    Vector2 keyCenter{};
    float keySize = 0;
    bool glyphWide = false; // 키 글자 칸에 지금 걸린 글꼴이 본문 글꼴인가
  };
  std::array<Line, 2> lines;
  BabyDoll::HudRoot::Image dot;
  BabyDoll::HudRoot::Image orbit;
  std::array<BabyDoll::HudRoot::Image, 32> ring;
  // 마지막으로 받은 상태와, Press가 붙잡아 둔 상태. heldLine: 눌린 줄(0 = 상호작용, 1 = 아이템), -1 = 없음.
  InteractionPromptState last;
  InteractionPromptState held;
  int heldLine = -1;
  float heldAt = 0;
  Impl() {
    for (auto &l : lines) {
      l.panel = root.AddPanel();
      l.key = root.AddImage();
      l.icon = root.AddImage();
      l.glyph = root.AddText(BabyDollHudStyle::PromptGlyph);
      l.glyph.view->SetFont(AssetManager::Get().LoadFont(BabyDollHudStyle::KeyGlyphFont()));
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
    bool legacy = false;    // 옛 모양(Kenney 키 그림, 옛 글자색)
    bool pressed = false;   // 누른 순간(Press가 붙잡은 줄)
    bool holdReady = false; // 숨기 준비: 점선 원이 든 키캡
    bool holding = false;   // 숨는 중: 눌려 어두운 키캡
  };
  // 아트 키캡 위에 키 이름을 쓴다. name이 비면 숨긴다. keyTop은 40px 키캡 칸의 위쪽이다.
  void PlaceGlyph(Line &l, const std::string &name, float keyTop, const Look &look, bool light) {
    using namespace BabyDollHudStyle;
    if (name.empty()) {
      root.Set(l.glyph, "", {}, {}, {}, 0.f);
      return;
    }
    const bool wide = NeedsWideFont(name);
    if (wide != l.glyphWide) {
      l.glyph.view->SetFont(AssetManager::Get().LoadFont(wide ? BodyFont() : KeyGlyphFont()));
      l.glyphWide = wide;
    }
    const float base = PromptGlyph * look.scale;
    float size = base;
    l.glyph.view->SetFontSize(size);
    l.glyph.view->SetText(name);
    l.glyph.view->Prepass(1);
    // 긴 이름(Shift, Space …)은 키캡 안쪽 폭에 맞게 줄인다.
    const float fit = PromptGlyphFit * look.scale;
    if (const float width = l.glyph.view->GetDesiredSize().x; width > fit) {
      size = (std::max)(PromptGlyphMin * look.scale, base * fit / width);
      l.glyph.view->SetFontSize(size);
    }
    // 보이는 글자 가운데를 원본(Barlow 24, 칸 위쪽 = 키 위쪽 + 2)과 같은 높이에 둔다.
    const float center = keyTop + PromptGlyphTop * look.scale + BarlowCenter * base;
    root.Set(l.glyph, name, {l.keyCenter.x, center - (wide ? NotoCenter : BarlowCenter) * size}, {},
             {.5f, 0.f}, 1.f, light ? PromptGlyphLight : PromptGlyphDark);
  }
  void Place(Line &l, Key key, const std::string &action, const Look &look) {
    using namespace BabyDollHudStyle;
    const bool showKey = look.active;
    // 아트 키캡: 옛 모양이 아니고 휠 클릭이 아닐 때. 휠 클릭·옛 모양은 Kenney 그림(없으면 "[ 키 ]" 글자).
    const bool artKey = showKey && !look.legacy && !NoArtKeycap(key);
    std::string path;
    float art = PromptKey; // 그림을 그리는 크기. 숨기 키캡은 그림 안 여백이 있어 더 크게 그린다.
    if (artKey) {
      path = look.holding     ? PromptKeyHoldingImage()
             : look.holdReady ? PromptKeyHoldReadyImage()
             : look.pressed   ? PromptKeyPressedImage()
                              : PromptKeyImage();
      if (look.holding || look.holdReady)
        art = PromptHoldArt;
    } else if (showKey) {
      path = KeyImage(key);
    }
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
    const float keyWidth = !path.empty() ? keySize + 12 : 0;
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
      // 새 모양은 커질 때(활성·누름) 키 가운데를 제자리에 두고 키가 사방으로 커지게 한다.
      // 옛 모양은 왼쪽 끝을 고정해 오른쪽으로만 늘어났다.
      if (!look.legacy)
        p.x -= PromptKey * (look.scale - 1) * .5f;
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
    // 글자색·그림자: 새 모양은 원본 값(SOURCE.md), 옛 모양은 예전 값.
    const Vector3 color = look.legacy ? (look.active ? White : Gray)
                                      : (look.active ? PromptLabel : PromptLocked);
    const Vector3 subColor = look.legacy ? color : PromptSub;
    const float subAlpha = look.legacy ? .85f : 1.f;
    const Vector2 shadow = look.legacy ? Vector2{2, 2} : Vector2{PromptShadowX, PromptShadowY};
    const float shadowAlpha = look.legacy ? .85f : 1.f;
    const Vector3 shadowColor = look.legacy ? Vector3{0, 0, 0} : PromptShadowColor;
    root.Set(l.panel, p, {width, height},
             look.shown && look.boxStyle ? .68f : 0, {.025f, .025f, .025f});
    const float mid = p.y + height * .5f;
    l.keyCenter = {p.x + pad + keySize * .5f, mid};
    l.keySize = keyWidth > 0 ? keySize : 0;
    const float artSize = art * look.scale;
    root.Set(l.key, path, {l.keyCenter.x - artSize * .5f, mid - artSize * .5f}, {artSize, artSize},
             {}, look.shown && keyWidth > 0 ? 1.f : 0.f, artKey ? Vector3{1, 1, 1} : White);
    // 키 글자: 평소·숨기 준비 키캡 위는 어둡게, 눌린·숨는 중 키캡 위는 밝게(원본 Pressed·Holding).
    // 마우스 왼쪽·오른쪽 버튼은 글자 대신 마우스 그림을 같은 규칙(어두운·밝은 그림)으로 얹는다.
    const bool lightGlyph = look.pressed || look.holding;
    const std::string keyName = artKey && look.shown ? InteractionPromptUi::KeyLabel(key) : std::string{};
    const char *mouseIcon = keyName.empty() ? nullptr : MouseKeyIcon(keyName, !lightGlyph);
    PlaceGlyph(l, mouseIcon ? std::string{} : keyName, mid - keySize * .5f, look, lightGlyph);
    const float iconSize = PromptMouseIcon * look.scale;
    root.Set(l.icon, mouseIcon ? mouseIcon : "", {l.keyCenter.x - iconSize * .5f, mid - iconSize * .5f},
             {iconSize, iconSize}, {}, mouseIcon ? 1.f : 0.f, Vector3{1, 1, 1});
    const float lineGap = 6;
    const float block = l.text.view->GetDesiredSize().y +
                        (twoLines ? l.sub.view->GetDesiredSize().y + lineGap : 0.f);
    // 새 모양은 원본처럼 글자 덩어리를 키 가운데보다 조금 올린다.
    const float lift = look.legacy ? 0.f : PromptTextLift * look.scale;
    const float textX = p.x + pad + keyWidth, textY = mid - block * .5f - lift,
                subY = textY + l.text.view->GetDesiredSize().y + lineGap;
    const bool showSub = look.shown && twoLines;
    root.Set(l.subShadow, look.sub, {textX + shadow.x, subY + shadow.y}, {}, {},
             showSub && !look.boxStyle ? shadowAlpha : 0.f, shadowColor);
    root.Set(l.sub, look.sub, {textX, subY}, {}, {}, showSub ? subAlpha : 0.f, subColor);
    // A안은 상자가 없으므로 밝은 바닥에서도 읽히게 그림자를 깐다.
    root.Set(l.shadow, label, {textX + shadow.x, textY + shadow.y}, {}, {},
             look.shown && !look.boxStyle ? shadowAlpha : 0.f, shadowColor);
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
                                 const InteractionPromptState &in) {
  if (!world)
    return;
  if (!impl)
    impl = std::make_unique<Impl>();
  auto &v = *impl;
  v.root.Attach(world);
  using namespace BabyDollHudStyle;
  // 누른 모양: Press가 붙잡아 둔 안내를 pressSeconds 동안 이번 상태 대신 그린다.
  // 안내가 숨는 프레임(메뉴·지도·연출 등)이나 옛 모양이면 바로 놓는다.
  v.last = in;
  if (v.heldLine >= 0 &&
      (!in.gameplay || in.legacyLook || in.time < v.heldAt || in.time - v.heldAt >= v.held.pressSeconds))
    v.heldLine = -1;
  const bool holdDraw = v.heldLine >= 0;
  const InteractionPromptState &s = holdDraw ? v.held : in;
  // 15장: 누르면 커졌다 돌아온다. 누른 모양을 보이는 시간(pressSeconds) 동안 한 번 커졌다 돌아온다.
  float pressScale = 1;
  if (holdDraw && v.held.pressSeconds > 0) {
    const float t = (in.time - v.heldAt) / v.held.pressSeconds;
    if (t < 1)
      pressScale = 1 + v.held.pressGrow * std::sin(t * 3.14159265f);
  }
  // 4 m 안 · 사용 범위 밖: 대상 위 작은 흰 점만 (키·글자 없음).
  const bool preview = s.interact && s.interactPreview;
  const bool dot = preview && s.interactAnchor.has_value();
  const Vector2 dotAt = s.interactAnchor.value_or(Vector2{});
  v.root.Set(v.dot, s.legacyLook ? InteractDotImage() : PromptNearbyDotImage(),
             {dotAt.x - PromptDot * .5f, dotAt.y - PromptDot * .5f}, {PromptDot, PromptDot}, {},
             dot ? (s.legacyLook ? .95f : 1.f) : 0.f, s.legacyLook ? White : Vector3{1, 1, 1});
  const bool line = s.interact && !preview;
  Impl::Look main;
  main.shown = line;
  main.active = s.interactActive;
  main.boxStyle = s.boxStyle;
  main.anchor = s.interactAnchor;
  // 아이템 줄(내려놓기)은 발 차례 버튼(WBP_FootTurn, 1080 기준 y 877~985) 위에 둔다.
  // 두 줄 간격(70)은 그대로라 상호작용 줄도 함께 올라간다.
  constexpr float ItemLineY = 805.f;
  main.bottomY = s.useItem ? ItemLineY - 70.f : 900.f;
  main.legacy = s.legacyLook;
  main.pressed = holdDraw && v.heldLine == 0;
  main.holdReady = s.hold && !s.holding;
  main.holding = s.holding;
  main.scale = main.pressed ? pressScale : s.interactScale;
  main.shake = s.shakeOffset;
  main.sub = s.interactSubAction;
  // 숨는 중 안내는 위 32 px · 아래 20 px (16장).
  main.textSize = s.holding ? 32.f : PromptText;
  v.Place(v.lines[0], s.interactKey,
          s.interactAction.empty() ? "상호작용" : s.interactAction, main);
  Impl::Look item;
  item.shown = s.useItem;
  item.bottomY = ItemLineY;
  item.boxStyle = s.boxStyle;
  item.legacy = s.legacyLook;
  item.pressed = holdDraw && v.heldLine == 1;
  item.scale = item.pressed ? pressScale : 1.f;
  v.Place(v.lines[1], s.useItemKey,
          s.useItemAction.empty() ? "내려놓기" : s.useItemAction, item);
  // 키 둘레 원: 시간 걸리는 동작은 차오르는 게이지, Hold 대상은 얇은 원형 테두리,
  // 누르고 있는 중에는 테두리 위를 점 하나가 끝없이 돈다(15·17장 B안, 1초 한 바퀴).
  // 아트 키캡에는 코드 테두리를 그리지 않는다. 숨기 준비 그림의 점선 원은 키캡 플랫 디자인(db13b8b)에서
  // 빠져 평소 키캡과 모양이 같다. 아트를 따라 원 없이 둘째 줄("누르고 있기")로만 알린다.
  const float progress = std::clamp(s.holdProgress, 0.f, 1.f);
  const Vector2 center = v.lines[0].keyCenter;
  const float radius = v.lines[0].keySize * .5f + 8;
  const bool artKey = !s.legacyLook && !NoArtKeycap(s.interactKey);
  const bool outline = line && (s.hold || s.holding) && progress <= 0 && !artKey;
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
void InteractionPromptUi::Press(float now) {
  if (!impl)
    return;
  auto &v = *impl;
  const InteractionPromptState &l = v.last;
  if (!l.gameplay || l.legacyLook)
    return;
  // 눌린 줄: 쓸 수 있는 상호작용 줄, 없으면 아이템 줄(내려놓기). 흰 점·잠김·숨기·카드 읽기는 제외한다.
  const bool main = l.interact && !l.interactPreview && l.interactActive && !l.hold &&
                    !l.holding && l.holdProgress <= 0;
  if (!main && !l.useItem)
    return;
  v.held = l;
  v.held.shakeOffset = 0;
  if (main)
    v.held.useItem = false;
  else
    v.held.interact = false;
  v.heldLine = main ? 0 : 1;
  v.heldAt = now;
}
Vector2 InteractionPromptUi::CanvasSize() const {
  return impl ? impl->root.CanvasSize() : Vector2{1920, 1080};
}
void InteractionPromptUi::Detach() {
  if (impl)
    impl->root.Detach();
}
