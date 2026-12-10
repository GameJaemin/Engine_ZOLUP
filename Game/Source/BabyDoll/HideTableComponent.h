#pragma once

#include "GameplaySpace.h"

#include "Component/Component.h"

#include <array>

struct HideTableSnapshot {
  int remainingUses = 1;
  bool broken = false;
  // 스티치의 첫 내리치기가 들어간 상태. 부서지기 전까지 망가진 모습을 보인다.
  bool damaged = false;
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
  // Entry directions in the same bit order, around the entry point axis
  // (1 = from the entry point side, 2 right, 4 opposite, 8 left).
  int entryMask = 15;
  bool entrySideOnly = false;
  Vector3 interactionPosition, authoredExit;
  std::size_t obstacleIndex = 0;

  void Enter(bool chasing, const Vector3 &entry);
  /** Validate the incoming route and a standing exit before consuming a use. */
  bool CanEnter(const Vector3 &entry, const GameplaySpace &space,
                float radius = 30, float height = 120) const;
  void Leave();
  void Break();
  /** 부수기의 첫 내리치기. 부서질 때까지 망가진 단계로 보인다. */
  void Strike() { damaged = true; }
  void Restore(const HideTableSnapshot &snapshot);
  HideTableSnapshot Capture() const { return {remainingUses, broken, damaged}; }
  /** 파괴 후 강제 탈출은 세 방향이 막혀도 현재 자리에 설 수 있으면 숨기 상태를
   * 해제한다. */
  bool FindExit(float viewYaw, const Vector3 &monster,
                const GameplaySpace &space, Vector3 &exit, bool forced = false,
                float radius = 30, float height = 120) const;
  /** One of the four exit directions (exitMask bit order: toward the authored
   * exit, its right, opposite, its left), whether the mask allows it, and
   * whether a player can stand there and reach it from the hiding point. */
  struct ExitCandidate {
    Vector3 position;
    bool allowed = false, safe = false;
  };
  std::array<ExitCandidate, 4> ExitCandidates(const GameplaySpace &space,
                                              float radius = 30,
                                              float height = 120) const;
  /** The four entry directions turned around the entry point (same order). */
  std::array<ExitCandidate, 4> EntryCandidates(const GameplaySpace &space,
                                               float radius = 30,
                                               float height = 120) const;
  /** Which entry direction (0-3) a player standing at from approaches from. */
  int EntryDirection(const Vector3 &from) const;
  /** True when entryMask lets a player at from start hiding. */
  bool AllowsEntryFrom(const Vector3 &from) const;
  std::vector<Vector3> AvailableExits(const GameplaySpace &space,
                                      float radius = 30, float height = 120,
                                      const Vector3 *entry = nullptr) const;
  bool IsBroken() const { return broken; }
  bool IsDamaged() const { return damaged; }
  /** 0 = 멀쩡함, 1 = 망가짐(첫 내리치기 후), 2 = 부서짐(파편). */
  int VisualStage() const { return broken ? 2 : damaged ? 1 : 0; }
  bool IsBreakableOccupancy() const { return breakableOccupancy; }
  int GetRemainingUses() const { return remainingUses; }

private:
  std::array<ExitCandidate, 4> Candidates(const Vector3 &anchor,
                                          const Vector3 &fallback, int mask,
                                          const GameplaySpace &space,
                                          float radius, float height) const;
  Vector3 entryPosition;
  bool occupied = false;
  int remainingUses = 1;
  bool broken = false;
  bool damaged = false;
  bool breakableOccupancy = false;
};
