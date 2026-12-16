#pragma once
struct ContentItem;
namespace LevelDesign {
// 설정 '게임' 탭 "미니게임 난이도"를 반영한 장치 값. 규칙(StepScenario)과 화면이 같이 쓴다.
// 2026-12-16 기획 구두 요청: 쉬움이면 발전기 배터리 3칸, 파란 칸 넓게, 컨베이어 시간 두 배.
// 바늘 속도 절반은 사용자 판단(같은 날).
struct MiniGameTuning {
  // 발전기: 채울 배터리 칸 수, 기본 판정 폭, 추적 보너스 폭(0~1, 합 ≤ 1).
  int generatorCount = 5;
  float window = .08f, windowBonus = .14f;
  // 발전기 바늘 속도(초당 트랙 길이 비율, 1이면 한쪽 끝에서 반대쪽까지 1초).
  float markerSpeed = .8f;
  // 컨베이어: 한 번 자를 때 주는 시간(초).
  float conveyorSeconds = 10;
};
// easy가 거짓이면 장치 값 그대로다.
MiniGameTuning TuneMiniGame(const ContentItem &device, bool easy);
} // namespace LevelDesign
