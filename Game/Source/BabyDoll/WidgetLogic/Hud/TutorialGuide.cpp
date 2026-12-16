#include "TutorialGuide.h"
#include <algorithm>
namespace BabyDoll::WidgetLogic {
namespace {
// 나타날 때와 1 → 0.5 → 0으로 바뀔 때 알파를 이 시간에 걸쳐 바꾼다(기획에 없어 정한 값).
constexpr float FadeSeconds = .3f;
} // namespace

void TutorialGuide::Start(float now) {
  phase = Phase::Waiting;
  startTime = now;
  alpha = 0;
  baseSteps = 0;
}

void TutorialGuide::Stop() {
  phase = Phase::Off;
  alpha = 0;
}

float TutorialGuide::Update(float now, float elapsed, bool ready, int steps,
                            const TutorialTiming &timing) {
  if (phase == Phase::Off)
    return 0;
  if (phase == Phase::Waiting) {
    // 게임 시간이 처음으로 돌아갔으면(새 게임) 거기서부터 센다.
    startTime = (std::min)(startTime, now);
    if (!ready || now - startTime < timing.delay)
      return 0;
    phase = Phase::Showing;
    baseSteps = steps;
  }
  // 걸음 수가 처음으로 돌아갔으면 거기서부터 센다.
  baseSteps = (std::min)(baseSteps, steps);
  const int walked = steps - baseSteps;
  const float target = walked >= timing.hideSteps   ? 0.f
                       : walked >= timing.halfSteps ? .5f
                                                    : 1.f;
  const float change = elapsed / FadeSeconds;
  alpha = alpha < target ? (std::min)(target, alpha + change) : (std::max)(target, alpha - change);
  if (target <= 0 && alpha <= 0)
    Stop();
  return alpha;
}
} // namespace BabyDoll::WidgetLogic
