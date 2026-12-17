#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"
#include <string>

/**
 * 맵에 놓은 애니메이션 소품(glTF 프리팹)의 클립을 재생한다. 소품 프리팹의 부모 오브젝트나 프리팹 루트에 붙인다.
 * 이 오브젝트와 자손의 AnimationComponent를 모두 찾아 같은 클립을 재생한다.
 * - trigger 0: Play 시작과 함께 재생 (파쇄기 날처럼 계속 도는 것은 loop를 켠다).
 * - trigger 1: 플레이어(GameRig role "player", 없으면 활성 카메라)가 radiusCm 안에 들어오면 재생.
 *   위아래로 verticalCm보다 멀면(다른 층) 들어온 것으로 보지 않는다.
 *   replay가 켜져 있으면 반경을 벗어났다 다시 들어올 때마다 처음부터 다시 재생한다.
 * - trigger 2: 레벨 시나리오 조건(condition, 예: "broken:doll.shutter")이 참이 되면 한 번 재생한다.
 *   조건은 게임이 매 프레임 Follow로 알려 준다. 조건이 다시 거짓이 되면(문 닫기, 체크포인트 복원) 클립을 거꾸로 재생해 원래 자세로 돌아간다.
 *   loop나 hiddenUntil을 켠 소품은 거꾸로 재생하지 않고 바로 원래 자세로 되돌린다.
 *   hiddenUntil을 켜면 조건이 참이 되기 전까지 자식 오브젝트를 숨긴다 (연결부에 끼워지는 배터리처럼).
 */
class PropAnimationComponent final : public Component {
public:
  std::string clip; // 재생할 클립 이름. 비우면 모델의 첫 클립
  int trigger = 0;
  bool loop = false;
  bool replay = false;
  float radiusCm = 400;
  float verticalCm = 300;
  std::string condition; // trigger 2에서 재생을 시작하는 시나리오 조건
  bool hiddenUntil = false; // trigger 2: 조건이 참이 되기 전에는 자식을 숨김

  void BeginPlay() override;
  void Tick(float deltaTime) override;

  // 자손의 AnimationComponent에서 clip을 재생한다. 재생을 시작한 컴포넌트 수를 반환한다.
  int Fire();
  // trigger 2: 조건이 참이 되면 재생하고, 거짓으로 돌아가면 거꾸로 재생해 원래 자세로 되돌린다.
  void Follow(bool holds);
  static bool Register(TypeRegistry<Component> &registry);

private:
  bool inside = false;
  bool fired = false;
  // trigger 2: Fire 뒤 흐른 시간(초). 거꾸로 재생을 시작할 클립 시각이다.
  float playedTime = 0.0f;
  // trigger 2: 거꾸로 재생 중인 클립 시각(초). 0 이하면 거꾸로 재생하지 않는다.
  float reverseTime = 0.0f;
};
