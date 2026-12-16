#pragma once
#include "Component/Component.h"
#include "Core/Math/EulerAngles.h"
#include "Reflection/TypeRegistry.h"

#include <string>

/**
 * 비상 경광등. 붉은 스포트라이트(자식 오브젝트의 조명)를 달고 조건이 참인 동안 돌면서 경보음을 낸다.
 * - 이 오브젝트의 로컬 Z축(앞)을 축으로 돈다. 벽에 붙은 경광등이면 앞(Z)이 방 쪽을 보게 놓는다.
 * - 자식 조명은 꺼진 채로 시작하고, 켜져 있는 동안만 켜진다. 자식 조명의 세기·색·각도는 그 조명에서 고친다.
 * - condition이 참이고 stopCondition이 거짓인 동안 켜진다 (예: doll.alarm, power).
 * - 경보음은 soundCue 큐를 이 위치에서 반복한다 (기본: 동력 발전기 경보 alarm_generator). 비우면 소리 없이 돈다.
 * 게임이 매 시나리오 갱신마다 Follow로 켜짐을 알려 준다. 수치는 플레이 중에도 Inspector에서 바로 바뀐다.
 */
class EmergencyBeaconComponent final : public Component {
public:
  std::string condition = "doll.alarm";  // 켜는 조건
  std::string stopCondition = "power";   // 참이 되면 끈다. 비우면 계속 켜 둔다
  float spinDegreesPerSecond = 270.0f;   // 도는 속도 (도/초)
  std::string soundCue = "alarm_generator"; // 켜져 있는 동안 반복하는 소리 큐 (AudioCues.json). 비우면 소리 없음
  float soundVolume = 1.0f;

  EmergencyBeaconComponent();
  void BeginPlay() override;
  void EndPlay() override;
  void Tick(float deltaTime) override;

  void Follow(bool active);
  bool IsActive() const { return active; }

  static bool Register(TypeRegistry<Component> &registry);

private:
  void SetLights(bool on);

  EulerAngles authored;  // 놓인 회전. 켜져 있는 동안 roll(Z)만 더해 돈다
  float angle = 0.0f;
  bool captured = false;
  bool active = false;
};
