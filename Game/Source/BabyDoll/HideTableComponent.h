#pragma once

#include "GameplaySpace.h"

#include "Component/Component.h"

struct HideTableSnapshot {
  int remainingUses = 1;
  bool broken = false;
};

/** 모델 이름과 무관하게 은신처의 수명과 안전한 출입 경로를 관리한다.
 * 플레이어와 AI를 직접 참조하지 않는다. */
class HideTableComponent final : public Component {
public:
  Vector3 center;
  bool authored = false, customVisual = false, breakable = true;
  float interactionRadius = 330;
  int initialUses = 1;
  int exitMask = 15;
  bool entrySideOnly = false;
  Vector3 interactionPosition, authoredExit;
  std::size_t obstacleIndex = 0;

  void Enter(bool chasing, const Vector3 &entry);
  /** Validate the incoming route and a standing exit before consuming a use. */
  bool CanEnter(const Vector3 &entry, const GameplaySpace &space,
                float radius = 30, float height = 120) const;
  void Leave();
  void Break();
  void Restore(const HideTableSnapshot &snapshot);
  HideTableSnapshot Capture() const { return {remainingUses, broken}; }
  /** 파괴 후 강제 탈출은 세 방향이 막혀도 현재 자리에 설 수 있으면 숨기 상태를
   * 해제한다. */
  bool FindExit(float viewYaw, const Vector3 &monster,
                const GameplaySpace &space, Vector3 &exit, bool forced = false,
                float radius = 30, float height = 120) const;
  std::vector<Vector3> AvailableExits(const GameplaySpace &space,
                                      float radius = 30, float height = 120,
                                      const Vector3 *entry = nullptr) const;
  bool IsBroken() const { return broken; }
  bool IsBreakableOccupancy() const { return breakableOccupancy; }
  int GetRemainingUses() const { return remainingUses; }

private:
  Vector3 entryPosition;
  bool occupied = false;
  int remainingUses = 1;
  bool broken = false;
  bool breakableOccupancy = false;
};
