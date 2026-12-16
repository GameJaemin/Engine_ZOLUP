#pragma once
#include "Component/Component.h"
#include "Core/Math/Vector3.h"
#include "Reflection/TypeRegistry.h"
#include "WeakObjectPtr.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class GameObject;
class Material;
class SplineComponent;
class StaticMeshComponent;

/**
 * 조건 발광. 레벨 시나리오 조건이 참이 되면 지정한 오브젝트(예: 전류가 흐르는 배관 조각)의 메시를 빛나게 한다.
 * 맵의 빈 오브젝트에 붙이고 targets에 빛낼 오브젝트 이름을 쉼표로 적는다. 그 오브젝트와 자손의 메시가 모두 빛난다.
 * - 이름 끝에 *를 붙이면 그 글자로 시작하는 이름을 모두 고른다 (예: 배관A_빨강_*).
 * - 이름 앞에 !를 붙이면 그 이름(또는 *로 시작 일치)을 뺀다. 다른 발광 오브젝트가 맡은 조각을 겹치지 않게 뺄 때 쓴다.
 * - materialFilter를 적으면 재질 이름에 그 글자가 든 슬롯만 빛난다 (예: Red → 빨간 칠만, 검은 이음부는 그대로).
 * - 맥동은 path(전류 경로 스플라인)를 따라 처음 점에서 끝 점 쪽으로 흐른다. path가 없으면 이 오브젝트 위치에서 멀어지는 쪽으로 흐른다.
 *   reverseCondition이 참인 동안은 반대로 흐른다 (예: 발전기를 켠 뒤 전류 방향이 바뀌는 구간).
 * - 켜질 때는 조각 하나씩 차례로 켜진다. 흐름 방향(path 처음 → 끝, 흐름 속도가 음수거나 reverseCondition이면 반대)의
 *   앞쪽 조각부터 revealSpeedCm 속도로 불이 번진다. 0이면 한꺼번에 켜진다. 맵을 불러올 때 이미 참이면 바로 다 켜져 있다.
 * - 조건이 다시 거짓이 되면(체크포인트 복원 등) 서서히 꺼지고 원래 재질로 돌아간다.
 * 한 메시는 발광 오브젝트 하나만 맡게 한다 (둘이 같은 메시를 맡으면 재질을 서로 덮어쓴다).
 * 엔진을 고치지 않고 재질 교체만 쓴다: 원래 재질에 발광 텍스처(한 픽셀 색)를 넣은 사본을 밝기 단계별로 만들어 두고,
 * 매 프레임 조각마다 알맞은 단계로 갈아 끼운다. 발광 텍스처는 0~1 색이라 가장 밝은 단계가 색 그대로(블룸 없음)다.
 * 게임이 매 시나리오 갱신마다 Follow로 조건 결과를 알려 준다. 수치는 플레이 중에도 Inspector에서 바로 바뀐다.
 */
class ConditionGlowComponent final : public Component {
public:
  ConditionGlowComponent();
  ~ConditionGlowComponent() override;

  std::string condition;                        // 켜는 조건 (예: upper.power). 비우면 플레이 시작과 함께 켠다
  std::string reverseCondition;                 // 참인 동안 흐름 방향을 뒤집는 조건. 비우면 뒤집지 않는다
  std::string targets;                          // 빛낼 오브젝트 이름, 쉼표로 구분. 끝의 *는 앞부분 일치, 앞의 !는 제외
  std::string materialFilter;                   // 재질 이름에 이 글자(쉼표로 여러 개)가 든 슬롯만 빛낸다. 비우면 모두
  Vector3 color = {0.35f, 0.75f, 1.0f};         // 발광 색 (선형 RGB, 0~1)
  float intensity = 1.0f;                       // 발광 세기 (0~1, 1이면 색 그대로)
  float fadeInSeconds = 0.8f;                   // 켜질 때 밝아지는 시간
  float fadeOutSeconds = 0.5f;                  // 꺼질 때 어두워지는 시간
  float pulseAmount = 0.45f;                    // 맥동 깊이 (0 = 일정한 빛, 1 = 맥동 사이가 꺼짐)
  float pulseLengthCm = 250.0f;                 // 맥동 한 마디 길이
  float pulseSpeedCm = 500.0f;                  // 맥동이 흐르는 속도 (cm/s). 음수면 반대로 흐른다
  int steps = 12;                               // 밝기 단계 수 (많을수록 부드럽고 재질이 늘어난다)
  float revealSpeedCm = 400.0f;                 // 켜질 때 불이 조각에서 조각으로 번지는 속도 (cm/s). 0이면 한꺼번에

  SplineComponent *GetPath() const;
  void SetPath(SplineComponent *newPath);

  void BeginPlay() override;
  void EndPlay() override;
  void Tick(float deltaTime) override;

  // 조건 결과. active가 참이면 켜지고 거짓이면 꺼진다. reversed가 참이면 흐름이 반대다.
  void Follow(bool active, bool reversed);

  static bool Register(TypeRegistry<Component> &registry);

private:
  struct Target {
    GameObject *object = nullptr;
    StaticMeshComponent *mesh = nullptr;
    std::vector<std::shared_ptr<const Material>> originals; // 켜기 전 슬롯별 덮어쓴 재질 (비어 있으면 메시 재질)
    float distanceCm = 0.0f;
    int shownStep = 0; // 지금 걸린 밝기 단계. 0은 원래 재질
    float lit = 0.0f;  // 이 조각이 켜진 정도 0~1
  };
  void Resolve();
  void Show(Target &target, int step);
  void Restore();
  bool Glows(const Material &material) const;
  const std::vector<std::shared_ptr<const Material>> &Levels(const std::shared_ptr<const Material> &source);

  WeakObjectPtr<SplineComponent> path;          // 맥동이 따라 흐를 전류 경로. 비우면 이 오브젝트에서 퍼진다
  std::vector<Target> found;
  std::string resolvedTargets;
  std::string resolvedFilter;
  const SplineComponent *resolvedPath = nullptr;
  bool resolved = false;
  bool on = false;
  bool reverse = false;
  bool wasWanted = false;
  bool settled = false;      // 플레이 시작 뒤 첫 판정을 했는지 (불러올 때 이미 켜진 배관은 차례 없이 켠다)
  bool revealForward = true; // 켜질 때 경로 앞쪽(거리 작은 쪽)부터 번지는지
  float front = 0.0f;        // 켜지기 시작한 뒤 불이 번진 거리 (cm)
  float travel = 0.0f; // 맥동이 지금까지 흐른 거리 (cm). 방향이 바뀌어도 이어진다
  float startDelay = 0.0f;
  // 원래 재질마다 밝기 단계별 발광 사본 (단계 1..steps). 색이나 단계 수가 바뀌면 다시 만든다.
  std::map<const Material *, std::vector<std::shared_ptr<const Material>>> levels;
  Vector3 levelsColor = {-1.0f, -1.0f, -1.0f};
  int levelsSteps = 0;
};
