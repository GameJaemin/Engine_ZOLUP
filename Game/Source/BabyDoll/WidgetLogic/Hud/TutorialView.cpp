#include "TutorialView.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include "../../LevelScenario.h"
#include "../../PlayerMoveComponent.h"
#include "Core/Log.h"
#include <algorithm>
#include <cmath>
namespace BabyDoll::WidgetLogic {
namespace {
constexpr const char *WidgetPath = "Game/Content/BabyDoll/UI/WidgetLogic/Hud/WBP_Tutorial.widget.json";
// 작은 키(30×28) 윗면에 들어가는 글자 폭. 발 차례 버튼(96px 키에 64px, 키캡 폭의 2/3)과 같은 비율이다.
// 이보다 넓은 키 이름(Shift, 좌클릭 등)은 줄이고, 아래 크기보다는 줄이지 않는다.
constexpr float MaxGlyphWidth = 20, MinGlyphSize = 8;
} // namespace

TutorialView::TutorialView() : screen(WidgetPath) {}
TutorialView::~TutorialView() = default;

bool TutorialView::Bind() {
  if (bound)
    return true;
  if (bindFailed || !screen.Load()) {
    bindFailed = true;
    return false;
  }
  bool found = glyphs[0].Bind(screen, "WalkLeftGlyph");
  found = glyphs[1].Bind(screen, "WalkRightGlyph") && found;
  if (!found) {
    // 빠진 칸 이름은 FindWidget이 경고로 남겼다.
    Log::Write(LogLevel::Error, "BabyDoll", std::string("Tutorial widget is missing named elements: ") + WidgetPath);
    bindFailed = true;
    return false;
  }
  bound = true;
  return true;
}

bool TutorialView::Show(World *world, float alpha, const std::array<std::string, 2> &keys) {
  justShown = false;
  if (!Bind()) {
    Hide();
    return false;
  }
  alpha = std::clamp(alpha, 0.f, 1.f);
  if (alpha <= 0) {
    Clear();
    return true;
  }
  justShown = screen.Show(world);
  // 판·문구·마우스 그림은 위젯 파일 알파 × alpha. 반투명(아트 Tutorial_Half)도 이것으로 된다.
  screen.ResetAlpha(alpha);
  for (int i = 0; i < 2; ++i) {
    glyphs[i].Set(keys[i], MaxGlyphWidth, MinGlyphSize);
    glyphs[i].SetAlpha(alpha);
  }
  return true;
}

void TutorialView::Clear() {
  if (screen.Shown())
    screen.ResetAlpha(0);
}

void TutorialView::Hide() { screen.Hide(); }
} // namespace BabyDoll::WidgetLogic

// 메인 연결. 초반 조작 안내를 시작한다(새 게임에서 BeginWidgetRun이 부른다).
// 연출이 바뀌면 이 호출을 연출이 끝나는 곳으로 옮기거나, 맵 수치 tutorialDelay를 바꾼다.
void BabyDollApplication::StartTutorialGuide() { tutorialGuide.Start(gameTime); }

void BabyDollApplication::UpdateTutorialScreen(float elapsed, float fade, bool shown) {
  using namespace BabyDoll::WidgetLogic;
  TutorialTiming timing;
  if (levelScenario) {
    timing.delay = levelScenario->Tune("tutorialDelay", timing.delay);
    timing.halfSteps = static_cast<int>(std::lround(levelScenario->Tune("tutorialHalfSteps", float(timing.halfSteps))));
    timing.hideSteps = static_cast<int>(std::lround(levelScenario->Tune("tutorialHideSteps", float(timing.hideSteps))));
  }
  // shown이 false면(혼자 하기 WASD 자유 이동, 발 걸음이 없다) 나타나지 않고 기다린다.
  // 이미 나타난 뒤에 WASD로 바꾸면 걸음이 안 세어져 사라지지 않으므로 끝낸다.
  // SD 이동으로 되돌려도 다시 뜨지 않는다(한 번 뜨는 안내).
  if (!shown && tutorialGuide.Showing())
    tutorialGuide.Stop();
  const bool ready = shown && fade > 0 && wakeLockRemaining <= 0;
  const float alpha = tutorialGuide.Update(gameTime, elapsed, ready, player ? player->GetStepCount() : 0, timing);
  if (!tutorialGuide.Active()) {
    tutorialScreen.Hide();
    return;
  }
  // 개발자 도구의 '옛 HUD 화면'을 켜면 숨긴다(옛 HUD에는 이 안내가 없었다).
  if (legacyHudUi) {
    tutorialScreen.Clear();
    return;
  }
  const std::array<std::string, 2> keys = {
      GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]),
      GameKeyBindings::Name(inputAdapter.keys.RightFoot(soloControls))};
  tutorialScreen.Show(GetWidgetWorld(), fade * alpha, keys);
  if (tutorialScreen.JustShown())
    RaiseLayersOverHud();
}
