#pragma once
namespace BabyDoll::WidgetLogic {
// 초반 조작 안내가 뜨는 때와 사라지는 걸음 수. 맵 공통 수치(GameRulesComponent)
// tutorialDelay · tutorialHalfSteps · tutorialHideSteps로 맵마다 바꾼다.
struct TutorialTiming {
  // Start부터 뜨기까지 게임 시간(초). 일시정지 동안은 흐르지 않는다. 시작 자막
  // (화면 아래, 4초)이 끝난 뒤에 뜨도록 4.5초다. 조작 잠금이 안 풀렸으면 더 기다린다.
  float delay = 4.5f;
  // 나타난 뒤 맞게 걸은 걸음 수. halfSteps면 반투명, hideSteps면 사라진다
  // (UI 기획서 v2 31장 TutorialFadeSteps 4 / 8, 제안 값).
  int halfSteps = 4, hideSteps = 8;
};

// 초반 조작 안내(UI 기획서 v2 9장)를 언제 얼마나 보일지 정한다. 화면은 모른다.
// 새 게임에서 Start → delay 뒤 나타남 → 걸음 수에 따라 1 → 0.5 → 0 → 끝.
// 체크포인트 재시작·이어하기는 Stop으로 끈다.
class TutorialGuide {
public:
  // now(게임 시간)부터 delay를 센다. 이미 떠 있으면 처음부터 다시 한다.
  void Start(float now);
  void Stop();
  bool Active() const { return phase != Phase::Off; }
  // 이미 나타났으면 true(기다리는 중이면 false).
  bool Showing() const { return phase == Phase::Showing; }
  // 매 프레임 부른다. 안내 알파(0~1)를 돌려준다.
  //   now: 게임 시간(초). elapsed: 지난 프레임부터 흐른 시간(알파를 부드럽게 바꾸는 데 쓴다).
  //   ready: 지금 나타나도 되는가(조작 잠금이 풀렸고 HUD가 보임).
  //   steps: 맞게 걸은 누적 걸음 수(PlayerMoveComponent::GetStepCount).
  float Update(float now, float elapsed, bool ready, int steps, const TutorialTiming &timing);

private:
  enum class Phase { Off, Waiting, Showing };
  Phase phase = Phase::Off;
  float startTime = 0, alpha = 0;
  // 나타난 순간의 걸음 수. 그 뒤 걸음만 센다.
  int baseSteps = 0;
};
} // namespace BabyDoll::WidgetLogic
