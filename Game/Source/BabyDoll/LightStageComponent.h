#pragma once
#include "Component/Component.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Vector3.h"
#include "Reflection/TypeRegistry.h"

#include <string>

/**
 * 조명 단계. 레벨 시나리오 진행에 따라 조명(또는 높이 안개)의 켜짐·세기·반경·색·각도·위치를 단계별 값으로 바꾼다.
 * 조명 오브젝트에 붙인다. 조명에 적힌 값 그대로가 1단계(처음 상태)다.
 * - 2단계: stage2Condition이 참이면 stage2 값으로 바뀐다 (예: upper.generator.on → 상층 발전기 성공).
 * - 3단계: stage3Condition이 참이면 stage3 값으로 바뀐다 (예: doll.alarm → 인형창고 경보). 2단계보다 우선한다.
 * - 조건을 비운 단계는 쓰지 않는다. 위치·회전은 "위치도 바꿈"을 켠 단계에서만 바뀐다.
 * - 바뀔 때는 즉시 바뀐다. 진행 상태에서 매번 다시 고르므로 체크포인트로 돌아오면 그때 단계로 돌아간다.
 * - 깜빡이는 조명(ProximityLightComponent)은 기준 세기를 바꿔 깜빡임이 끝난 뒤 새 세기로 돌아온다.
 * - 높이 안개에 붙이면 켜짐만 따른다.
 * 게임이 매 시나리오 갱신마다 Follow로 성립한 단계(1~3)를 알려 준다.
 */
class LightStageComponent final : public Component {
public:
  struct Stage {
    bool on = true;
    float intensity = 1.0f;
    float rangeCm = 1000.0f;
    Vector3 color = {1.0f, 1.0f, 1.0f};
    float outerConeDegrees = 45.0f;
    bool moves = false;
    Vector3 position = {0.0f, 0.0f, 0.0f};
    Vector3 rotation = {0.0f, 0.0f, 0.0f}; // 도 단위 pitch(X), yaw(Y), roll(Z)
  };

  std::string stage2Condition = "upper.generator.on";
  std::string stage3Condition = "doll.alarm";
  Stage stage2;
  Stage stage3;

  void BeginPlay() override;
  void EndPlay() override;

  // 성립한 단계 (1 = 처음 값, 2, 3). 단계가 바뀌었을 때만 조명을 고친다.
  void Follow(int stage);
  // 조건 결과로 단계를 고른다.
  int Pick(bool stage2Holds, bool stage3Holds) const;

  static bool Register(TypeRegistry<Component> &registry);

private:
  void Capture();
  void Apply(int stage);

  Stage authored;           // 플레이 시작 때 조명에 적혀 있던 값 (1단계)
  Quaternion authoredRotation;
  bool captured = false;
  bool moved = false;       // 위치를 바꾼 단계를 적용했는지 (1단계로 돌아갈 때 원래 자리로)
  int applied = 0;          // 지금 적용된 단계. 0은 아직 없음
};
