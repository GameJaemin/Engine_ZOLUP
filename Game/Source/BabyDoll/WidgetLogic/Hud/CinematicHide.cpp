#include "CinematicHide.h"
#include <algorithm>
#include <limits>
namespace BabyDoll::WidgetLogic {
namespace {
// 숨을 때와 나타날 때 이 시간에 걸쳐 바꾼다(기획서에 없어 우리 설계 문서 3.8의 0.3초).
constexpr float FadeSeconds = .3f;
} // namespace

void CinematicHide::StartIntro() {
  introStarted = introPending = true;
  // 첫 Update의 게임 시간부터 센다(새 게임은 게임 시간이 0으로 돌아간다).
  lockedAt = (std::numeric_limits<float>::max)();
}

void CinematicHide::StopIntro() { introStarted = introPending = false; }

float CinematicHide::Update(float now, float elapsed, bool cut, bool locked,
                            const CinematicHideRules &rules) {
  if (introPending) {
    if (locked || now < lockedAt)
      lockedAt = now;
    if (!locked && now - lockedAt >= rules.introDelay)
      introPending = false;
  }
  hiding = (rules.cut && cut) || (rules.intro && introPending);
  // 시작 화면에서 넘어오는 순간 HUD가 반쯤 보였다 사라지지 않게 바로 숨긴다.
  if (introStarted && rules.intro && hiding)
    alpha = 0;
  introStarted = false;
  const float target = hiding ? 0.f : 1.f, change = elapsed / FadeSeconds;
  alpha = alpha < target ? (std::min)(target, alpha + change) : (std::max)(target, alpha - change);
  return alpha;
}
} // namespace BabyDoll::WidgetLogic
