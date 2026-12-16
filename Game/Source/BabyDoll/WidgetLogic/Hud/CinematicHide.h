#pragma once
namespace BabyDoll::WidgetLogic {
// 연출 중 HUD 숨김의 켜고 끄기. 맵 공통 수치(GameRulesComponent) hudHideCut ·
// hudHideIntro · hudIntroDelay로 맵마다 바꾼다. 둘 다 끄면 이 기능 전과 같다.
struct CinematicHideRules {
  // 컷(시나리오가 카메라를 잡고 있는 동안)에 숨긴다.
  bool cut = true;
  // 시작 연출(새 게임·이어하기 → 조작 잠금이 풀릴 때까지)에 숨긴다.
  bool intro = true;
  // 조작 잠금이 풀린 뒤 더 숨겨 둘 게임 시간(초).
  float introDelay = 0;
};

// 연출 중에는 HUD를 숨긴다(UI 기획서 v2 29장). HUD의 기존 숨김 조건(메뉴·모델 보기·
// 점프스케어·읽기 창 등)과 따로 계산한 값이고, 쓰는 쪽이 기존 값에 곱한다.
// 화면은 모른다. HUD를 새로 만들거나 고치면 Alpha()를 곱하거나 Hiding()을 본다.
class CinematicHide {
public:
  // 시작 연출을 시작한다. 다음 Update에서 HUD를 곧바로(페이드 없이) 숨기고
  // 조작 잠금이 풀리기를 기다린다.
  void StartIntro();
  // 시작 연출 대기를 끝낸다(층 이동처럼 시작 연출이 없는 경우).
  void StopIntro();
  // 매 프레임 부른다. HUD에 곱할 값(0~1)을 돌려준다.
  //   now: 게임 시간(초, 일시정지 동안 멈춤). elapsed: 지난 프레임부터 흐른 시간.
  //   cut: 시나리오가 카메라를 잡고 있다. locked: 조작 잠금(Wake_Up·시작 카메라 전환) 중이다.
  float Update(float now, float elapsed, bool cut, bool locked, const CinematicHideRules &rules);
  // 마지막 Update의 값. HUD 루트 밖(소음 링 등)에서 곱한다.
  float Alpha() const { return alpha; }
  // 지금 숨기는 중인가(페이드와 관계없이). 바로 꺼야 하는 것(상호작용 안내)에 쓴다.
  bool Hiding() const { return hiding; }

private:
  bool introStarted = false, introPending = false, hiding = false;
  // 조작 잠금이 마지막으로 걸려 있던 게임 시간.
  float lockedAt = 0;
  float alpha = 1;
};
} // namespace BabyDoll::WidgetLogic
