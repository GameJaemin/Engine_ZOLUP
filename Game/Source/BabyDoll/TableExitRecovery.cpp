#include "TableExitRecovery.h"
#include "GameplaySpace.h"
#include <cmath>

std::optional<Vector3>
SafeTableExitLanding(const GameplaySpace &space, const Vector3 &current,
                     std::span<const Vector3> alternatives, float radius,
                     float height) {
  const auto safe = [&](const Vector3 &point) {
    const auto ground = space.GroundHeight(point, current.y);
    return ground && std::abs(*ground - point.y) < 1.f &&
           std::abs(*ground - current.y) < 1.f &&
           space.IsFree(point, radius, height) &&
           space.CanTraverse(current, point, radius, 75.f);
  };
  if (safe(current))
    return current;
  for (const auto &target : alternatives)
    for (float fraction : {1.f, .75f, .5f, .25f}) {
      const auto point = Vector3::Lerp(current, target, fraction);
      if (safe(point))
        return point;
    }
  return {};
}
