#include "FootTurnView.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include "../../LevelScenario.h"
#include "../../PlayerMoveComponent.h"
#include "../../PlayerUi.h"
#include "Core/Log.h"
#include "Core/Math/Vector3.h"
#include "UI/CanvasPanelSlot.h"
#include "UI/ImageWidget.h"
#include "UI/TextBlock.h"
#include <algorithm>
#include <cmath>
#include <string>
namespace BabyDoll::WidgetLogic {
namespace {
#define HUD_DIR "Game/Content/BabyDoll/UI/WidgetLogic/Hud/"
constexpr const char *WidgetPath = HUD_DIR "WBP_FootTurn.widget.json";
// 발마다 차례 아님(Idle) · 차례(Active) · 누름(Pressed) 키캡.
constexpr const char *KeycapPaths[2][3] = {
    {HUD_DIR "Textures/Key_P1_Idle.png", HUD_DIR "Textures/Key_P1_Active.png",
     HUD_DIR "Textures/Key_P1_Pressed.png"},
    {HUD_DIR "Textures/Key_P2_Idle.png", HUD_DIR "Textures/Key_P2_Active.png",
     HUD_DIR "Textures/Key_P2_Pressed.png"}};
constexpr const char *CorrectRimPath = HUD_DIR "Textures/Key_Correct_Rim.png",
                     *MistakeRimPath = HUD_DIR "Textures/Key_Mistake_Rim.png";
#undef HUD_DIR
// 틀렸을 때 흔들림: 표시 시간 동안 좌우로 이만큼 왕복하며 점점 작아진다(기획서에 없어 정한 값).
constexpr float ShakeCycles = 3;
// 위젯 기본값에 없는 상태 색(선형). 아트 FootTurn 7장(Blue·Reset·Correct·Mistake)의 값이다.
// 키 글자: 차례 버튼 위는 어둡게, 차례 아님·누름 버튼 위는 밝게.
const Vector3 GlyphDark{0.006049f, 0.01096f, 0.014444f};
const Vector3 GlyphLight{0.913099f, 0.904661f, 0.854993f};
// 이름표: 차례·누름이면 그 발 색, 차례 아님·실수면 회색.
const Vector3 LabelColors[2] = {{0.283149f, 0.658375f, 0.930111f},
                                {0.896269f, 0.412543f, 0.584078f}};
const Vector3 LabelGray{0.491021f, 0.552011f, 0.552011f};
// 혼자 하기 이름표. 아트에는 "P1 · 왼발 / P2 · 오른발"뿐이라 앞을 뺐다.
constexpr const char *SoloLabels[2] = {"왼발", "오른발"};
// 키캡 윗면은 96px 중 약 86px이다(192px 원본 그림 기준). 키 이름이 키캡 폭의 2/3보다 넓으면
// 글자를 줄인다(Shift, 휠 클릭 등). 너무 작아지지 않게 아래 한계를 둔다.
constexpr float MaxGlyphWidth = 64, MinGlyphSize = 16;

std::string Prefixed(int foot, const char *name) {
  return std::string(foot == 0 ? "P1" : "P2") + name;
}
} // namespace

FootTurnView::FootTurnView() : screen(WidgetPath) {}
FootTurnView::~FootTurnView() = default;

bool FootTurnView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  bool found = true;
  for (int i = 0; i < 2; ++i) {
    auto &k = keys[i];
    k.keycap = screen.Find<ImageWidget>(Prefixed(i, "Keycap"));
    k.feedback = screen.Find<ImageWidget>(Prefixed(i, "Feedback"));
    k.label = screen.Find<TextBlock>(Prefixed(i, "Label"));
    k.keycapSlot = k.keycap ? dynamic_cast<CanvasPanelSlot *>(k.keycap->GetSlot()) : nullptr;
    k.feedbackSlot = k.feedback ? dynamic_cast<CanvasPanelSlot *>(k.feedback->GetSlot()) : nullptr;
    found = k.glyph.Bind(screen, Prefixed(i, "Glyph")) && found && k.keycapSlot && k.feedbackSlot && k.label;
    if (k.label)
      k.coopLabel = k.label->GetText();
    if (k.keycapSlot && k.feedbackSlot) {
      k.keycapLeft = k.keycapSlot->GetOffsets().left;
      k.feedbackLeft = k.feedbackSlot->GetOffsets().left;
      k.shift = 0;
    }
  }
  if (!found) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Foot turn widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  bool loaded = true;
  for (int i = 0; i < 2; ++i) {
    auto &k = keys[i];
    k.idle = LoadSprite(KeycapPaths[i][0]);
    k.active = LoadSprite(KeycapPaths[i][1]);
    k.pressed = LoadSprite(KeycapPaths[i][2]);
    loaded = loaded && k.idle && k.active && k.pressed;
  }
  correctRim = LoadSprite(CorrectRimPath);
  mistakeRim = LoadSprite(MistakeRimPath);
  // 빈 스프라이트는 흰 사각형으로 그려지므로, 그림이 하나라도 없으면 옛 버튼을
  // 쓴다. 없는 파일 이름은 AssetManager가 남겼다.
  if (!loaded || !correctRim || !mistakeRim) {
    Log::Write(LogLevel::Error, "BabyDoll", "Foot turn textures could not be loaded");
    bindFailed = true;
    return false;
  }
  bound = true;
  return true;
}

bool FootTurnView::Show(World *world, const FootTurnFrame &f) {
  justShown = false;
  if (!Bind()) {
    Hide();
    return false;
  }
  clock += f.elapsed;
  // 정답: 걸음 수가 늘면 마지막으로 누른 발. 처음 본 프레임과 걸음 수가 줄었을
  // 때(다시 시작)는 깜빡이지 않는다.
  if (shownSteps >= 0 && f.stepCount > shownSteps && (f.lastFoot == 0 || f.lastFoot == 1)) {
    correctFoot = f.lastFoot;
    pressUntil = clock + f.timing.press;
    correctUntil = clock + f.timing.correct;
  }
  shownSteps = f.stepCount;
  // 오답: 같은 발을 두 번 누르면 게임이 그 발의 실수 표시 시간을 다시 채운다.
  for (int i = 0; i < 2; ++i) {
    if (f.mistakeTime[i] > shownMistakeTime[i]) {
      mistakeFoot = i;
      mistakeStart = clock;
      mistakeUntil = clock + f.timing.mistake;
    }
    shownMistakeTime[i] = f.mistakeTime[i];
  }
  const float fade = f.shown ? std::clamp(f.fade, 0.f, 1.f) : 0.f;
  if (fade <= 0) {
    Clear();
    return true;
  }
  justShown = screen.Show(world);
  screen.ResetAlpha(fade);
  for (int i = 0; i < 2; ++i) {
    auto &k = keys[i];
    // 안내를 끄면 차례 강조 없이 두 버튼 모두 차례 그림(아트 Reset)이다.
    const bool turn = !f.turnHint || f.nextFoot < 0 || f.nextFoot == i;
    const bool mistake = clock < mistakeUntil && mistakeFoot == i;
    // 맞게 누름: 누름 키캡(press초)과 흰 테두리(correct초)를 따로 센다.
    const bool flash = !mistake && clock < correctUntil && correctFoot == i;
    const bool pressed = !mistake && clock < pressUntil && correctFoot == i;
    k.keycap->SetSprite(pressed ? k.pressed : turn ? k.active : k.idle);
    k.keycap->SetAlpha(fade);
    // 정답·오답 테두리는 누른 결과라 안내를 꺼도 보인다.
    k.feedback->SetSprite(mistake ? mistakeRim : correctRim);
    k.feedback->SetAlpha(mistake || flash ? fade : 0.f);
    // 틀림: 버튼이 좌우로 흔들리며 점점 멈춘다(UI 기획서 v2 13장).
    float dx = 0;
    if (mistake && f.timing.mistake > 0) {
      const float t = std::clamp((clock - mistakeStart) / f.timing.mistake, 0.f, 1.f);
      dx = f.timing.shake * std::sin(t * ShakeCycles * 6.2831853f) * (1 - t);
    }
    Shift(k, dx);
    k.glyph.Set(f.keys[i], MaxGlyphWidth, MinGlyphSize);
    k.glyph.SetAlpha(fade);
    k.glyph.SetColor(turn && !pressed ? GlyphDark : GlyphLight);
    const std::string label = f.solo ? SoloLabels[i] : k.coopLabel;
    if (k.label->GetText() != label)
      k.label->SetText(label);
    k.label->SetColor(turn || pressed ? LabelColors[i] : LabelGray);
    k.label->SetAlpha(fade);
  }
  return true;
}

void FootTurnView::Clear() {
  if (screen.Shown())
    screen.ResetAlpha(0);
}

void FootTurnView::Shift(Key &k, float dx) {
  if (dx == k.shift)
    return;
  k.shift = dx;
  auto offsets = k.keycapSlot->GetOffsets();
  offsets.left = k.keycapLeft + dx;
  k.keycapSlot->SetOffsets(offsets);
  offsets = k.feedbackSlot->GetOffsets();
  offsets.left = k.feedbackLeft + dx;
  k.feedbackSlot->SetOffsets(offsets);
  k.glyph.SetShift(dx);
}

void FootTurnView::Hide() {
  screen.Hide();
  pressUntil = correctUntil = mistakeStart = mistakeUntil = -1;
  correctFoot = mistakeFoot = shownSteps = -1;
  shownMistakeTime = {};
}
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 발 상태에서 이번 프레임 버튼 값을 채운다. 발 판정은 바꾸지 않는다.
bool BabyDollApplication::UpdateFootTurnScreen(float elapsed, float fade, bool shown) {
  using namespace BabyDoll::WidgetLogic;
  // 개발자 도구의 '옛 HUD 화면'을 켜면 새 버튼을 숨기고 옛 버튼을 그린다.
  if (legacyHudUi || !player) {
    footTurnScreen.Clear();
    return false;
  }
  FootTurnFrame f;
  f.fade = fade;
  f.shown = shown;
  f.nextFoot = player->GetNextFoot();
  f.turnHint = !playerUi || playerUi->footHint;
  f.stepCount = player->GetStepCount();
  f.lastFoot = player->GetLastFoot();
  f.mistakeTime = footErrorTime;
  f.keys = {GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]),
            GameKeyBindings::Name(inputAdapter.keys.RightFoot(soloControls))};
  f.solo = soloControls && !OnlineActive();
  f.elapsed = elapsed;
  if (levelScenario) {
    f.timing.press = levelScenario->Tune("footPressSeconds", f.timing.press);
    f.timing.correct = levelScenario->Tune("footCorrectFlashSeconds", f.timing.correct);
    f.timing.mistake = levelScenario->Tune("footMistakeFlashSeconds", f.timing.mistake);
    f.timing.shake = levelScenario->Tune("footMistakeShake", f.timing.shake);
  }
  const bool drawn = footTurnScreen.Show(GetWidgetWorld(), f);
  if (footTurnScreen.JustShown())
    RaiseLayersOverHud();
  return drawn;
}

void BabyDollApplication::RaiseLayersOverHud() {
  if (!playerUi)
    return;
  // 새로 붙인 HUD 위젯은 위젯 층 맨 위에 가므로, 원래 그 위에 있던 층을 다시 올린다:
  // 맵 이동 때 화면을 덮는 어둡게 칸, 그리고 상호작용 안내(다음 프레임에 다시 붙는다).
  playerUi->levelFade.Detach();
  playerUi->levelFade.Attach(GetWidgetWorld());
  interactionPrompt.Detach();
}
