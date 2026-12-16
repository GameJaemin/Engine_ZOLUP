#include "KeyMappingView.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include "UI/Widget.h"
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define MENU_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Menu/"
#define MENU_TEX MENU_DIR "Textures/"
constexpr const char *WidgetPath = MENU_DIR "WBP_KeyMapping.widget.json";
// 줄 이름 Key_<이름>. GameKeyBindings::Action 순서다.
constexpr std::array<const char *, GameKeyBindings::Count> RowNames{
    "LeftFoot", "CoopRightFoot", "SoloRightFoot", "CoopUse", "SoloUse",
    "Forward",  "Back",          "Left",          "Right",   "Sprint"};
// 키 입력 대기 칸 글자(아트 KeyCapture 시안).
constexpr const char *CaptureText = "입력 대기";
} // namespace

KeyMappingView::KeyMappingView() : screen(WidgetPath) {}
KeyMappingView::~KeyMappingView() = default;

bool KeyMappingView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  bool found = chrome.Bind(screen, true);
  using MenuParts::KeyCapMinWidth, MenuParts::KeyCapSlice;
  found = p1.Load(MENU_TEX "Key_P1.png", KeyCapMinWidth, KeyCapSlice) && found;
  found = p2.Load(MENU_TEX "Key_P2.png", KeyCapMinWidth, KeyCapSlice) && found;
  found = solo.Load(MENU_TEX "Key_Solo.png", KeyCapMinWidth, KeyCapSlice) && found;
  found = capture.Load(MENU_TEX "Key_Capture.png", MenuParts::CaptureMinWidth, KeyCapSlice) && found;
  for (int action = 0; action < GameKeyBindings::Count; ++action) {
    const std::string name = std::string("Key_") + RowNames[action];
    auto &row = keys[action];
    row.panel = screen.Find<Widget>(name);
    row.highlight = screen.Find<ImageWidget>(name + "_Highlight");
    row.label = screen.Find<TextBlock>(name + "_Label");
    found = row.cap.Bind(screen, name + "_Cap", name + "_CapPlate", name + "_CapText",
                         name + "_CapLabel", name + "_CapIcon") &&
            row.panel && row.highlight && row.label && found;
    // P1 파랑: 왼발·협동 상호작용, P2 핑크: 협동 오른발, 나머지는 솔로 묶음.
    row.plates = action == GameKeyBindings::LeftFoot || action == GameKeyBindings::CoopUse ? &p1
                 : action == GameKeyBindings::CoopRightFoot                               ? &p2
                                                                                          : &solo;
  }
  reset = screen.Find<Widget>("Reset");
  resetHighlight = screen.Find<ImageWidget>("Reset_Highlight");
  resetText = screen.Find<TextBlock>("Reset_Text");
  message = screen.Find<TextBlock>("Message");
  found = reset && resetHighlight && resetText && message && found;
  if (message)
    defaultMessage = message->GetText();
  bound = found;
  bindFailed = !found;
  return bound;
}
#undef MENU_TEX
#undef MENU_DIR

bool KeyMappingView::Show(World *world, const MenuFrame &frame) {
  using namespace MenuParts;
  if (!Bind())
    return false;
  screen.Show(world);
  const float fade = frame.fade;
  screen.ResetAlpha(fade);
  for (int action = 0; action < GameKeyBindings::Count; ++action) {
    auto &row = keys[action];
    const bool chosen = action == frame.keySelected;
    row.highlight->SetAlpha(chosen ? fade : 0.f);
    row.label->SetColor(chosen ? Hover : Body);
    if (action == frame.keyCapturing)
      row.cap.Set(CaptureText, capture, fade, &Accent);
    else
      row.cap.Set(frame.keyNames[action], *row.plates, fade);
  }
  const bool resetChosen = frame.keySelected == GameKeyBindings::Count;
  resetHighlight->SetAlpha(resetChosen ? fade : 0.f);
  resetText->SetColor(resetChosen ? Hover : Body);
  const std::string &text = frame.notice ? *frame.notice : defaultMessage;
  message->SetText(text);
  if (text.empty())
    message->SetAlpha(0);
  chrome.Apply(frame.hint);
  return true;
}

void KeyMappingView::Hide() { screen.Hide(); }

int KeyMappingView::ActionAt(const Vector2 &absolute) const {
  if (!bound || !screen.Shown())
    return -1;
  for (int action = 0; action < GameKeyBindings::Count; ++action)
    if (Contains(*keys[action].panel, absolute))
      return action;
  return Contains(*reset, absolute) ? GameKeyBindings::Count : -1;
}
} // namespace BabyDoll::WidgetLogic
