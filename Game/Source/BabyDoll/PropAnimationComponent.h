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
 */
class PropAnimationComponent final : public Component {
public:
  std::string clip; // 재생할 클립 이름. 비우면 모델의 첫 클립
  int trigger = 0;
  bool loop = false;
  bool replay = false;
  float radiusCm = 400;
  float verticalCm = 300;

  void BeginPlay() override;
  void Tick(float deltaTime) override;

  // 자손의 AnimationComponent에서 clip을 재생한다. 재생을 시작한 컴포넌트 수를 반환한다.
  int Fire();
  static bool Register(TypeRegistry<Component> &registry);

private:
  bool inside = false;
  bool fired = false;
};
