#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"

#include <string>
#include <vector>

class GameObject;

/**
 * 카드 리더기의 LED 표시. 리더기 프리팹 루트에 붙인다.
 * - 평상시: 빨간 LED가 켜진 재질(항상 빨간 상태).
 * - 카드 없이 상호작용: 빨간 LED가 켜진 채 유지된다.
 * - 카드를 가지고 상호작용: 초록 LED가 켜진 재질로 showSeconds 동안 켜지고(빨강 꺼짐) 다시 빨강으로 돌아간다.
 * LED는 이 오브젝트 아래에서 이름에 redName / greenName이 들어간 객체의 메시다.
 * LED 아래(또는 LED 자신)의 조명 컴포넌트도 함께 켜고 끈다.
 * 판정은 게임이 한다: linkedID(상호작용한 배치의 designID)로 Notify가 불린다.
 * greenCondition(레벨 시나리오 조건)이 있으면 그 조건이 참인 동안 초록으로 계속 켜 둔다. 게임이 매 프레임 Hold로 알려 준다.
 */
class CardReaderComponent final : public Component {
public:
  std::string linkedID;     // 반응할 상호작용의 designID (리더기 배치 자신 또는 연결된 문)
  std::string redOffMaterial;   // 재질 경로(.material.json 또는 모델 재질). 비우면 메시 재질 그대로
  std::string redOnMaterial;
  std::string greenOffMaterial;
  std::string greenOnMaterial;
  std::string redName = "LED_Red";
  std::string greenName = "LED_Green";
  float showSeconds = 1.5f;
  std::string greenCondition; // 참인 동안 초록을 유지하는 시나리오 조건 (예: fired:TRG02_15)

  ~CardReaderComponent() override;
  void BeginPlay() override;
  void EndPlay() override;
  void Tick(float deltaTime) override;

  // accepted: 카드 인식(초록) / 거부(빨강)
  void Show(bool accepted);
  int GetState() const { return state; } // 0 평상시(빨강), 1 거부(빨강), 2 초록
  // greenCondition이 참이면 초록을 유지하고, 거짓으로 돌아가면 평상시로 되돌린다.
  void Hold(bool on);

  // Play 중인 모든 리더기 중 linkedID가 id인 것에 결과를 보여 준다. 반응한 리더기 수를 반환한다.
  static int Notify(const std::string &id, bool accepted);
  static bool Register(TypeRegistry<Component> &registry);

private:
  void Apply();
  void Collect();
  int state = 0;
  float remaining = 0;
  bool collected = false;
  bool held = false;
  std::vector<GameObject *> reds, greens;
};
