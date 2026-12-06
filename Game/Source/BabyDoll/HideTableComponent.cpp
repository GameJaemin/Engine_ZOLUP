#include "HideTableComponent.h"
#include <limits>

void HideTableComponent::Enter(bool chasing, const Vector3 &entry) {
  entryPosition = entry;
  occupied = true;
  breakableOccupancy = breakable && remainingUses == 0;
  if (breakable && chasing && remainingUses > 0) {
    --remainingUses;
  }
}

void HideTableComponent::Leave() {
  breakableOccupancy = false;
  occupied = false;
}
void HideTableComponent::Break() {
  broken = true;
  breakableOccupancy = false;
}

void HideTableComponent::Restore(const HideTableSnapshot &snapshot) {
  remainingUses = snapshot.remainingUses;
  broken = snapshot.broken;
  breakableOccupancy = false;
  occupied = false;
}

bool HideTableComponent::CanEnter(const Vector3 &entry,
                                  const GameplaySpace &space, float radius,
                                  float height) const {
  if (broken || !space.IsFree(entry, radius, height))
    return false;
  GameplaySpace route = space;
  if (obstacleIndex < route.obstacles.size())
    route.obstacles[obstacleIndex].enabled = false;
  const auto ground = route.GroundHeight(center, center.y);
  return ground && std::abs(*ground - center.y) < 1.f &&
         route.CanTraverse(entry, center, radius, 45) &&
         !AvailableExits(space, radius, height, &entry).empty();
}

std::vector<Vector3>
HideTableComponent::AvailableExits(const GameplaySpace &space, float radius,
                                   float height, const Vector3 *entry) const {
  std::vector<Vector3> exits;
  GameplaySpace candidateSpace = space;
  if (authored && obstacleIndex < candidateSpace.obstacles.size()) {
    candidateSpace.obstacles[obstacleIndex].enabled = false;
  }
  const Vector3 anchor = authored ? authoredExit : center + Vector3{0, 0, 230};
  Vector3 axis{anchor.x - center.x, 0, anchor.z - center.z};
  if (axis.Length() < .01f)
    axis = {interactionPosition.x - center.x, 0,
            interactionPosition.z - center.z};
  if (axis.Length() < .01f)
    axis = {0, 0, radius + 2};
  const auto safe = [&](const Vector3 &candidate) {
    const auto ground = candidateSpace.GroundHeight(candidate, candidate.y);
    return ground && std::abs(*ground - candidate.y) < 1.f &&
           space.IsFree(candidate, radius, height) &&
           candidateSpace.CanTraverse(center, candidate, radius, 45);
  };
  int direction = 0;
  for (Vector3 offset : {axis, Vector3{axis.z, 0, -axis.x}, axis * -1.0f,
                         Vector3{-axis.z, 0, axis.x}}) {
    if (!(exitMask & (1 << direction++))) {
      continue;
    }
    Vector3 candidate = center + offset;
    // The four exits share an authored axis, but a rectangular/rotated table
    // has a different clearance on each side. Never land inside our own body.
    if (authored && obstacleIndex < space.obstacles.size()) {
      const auto &own = space.obstacles[obstacleIndex];
      Vector3 direction{offset.x, 0, offset.z};
      const float length = direction.Length();
      if (length > .01f) {
        direction = direction / length;
        // Compute clearance from the actual transformed body. A fixed 160cm
        // search cap cannot support large or scaled replacement art.
        float near = 0, far = std::numeric_limits<float>::max();
        for (int axisIndex : {0, 2}) {
          float p = axisIndex == 0 ? center.x : center.z;
          float d = axisIndex == 0 ? direction.x : direction.z;
          float lo =
              (axisIndex == 0 ? own.minimum.x : own.minimum.z) - radius - 2;
          float hi =
              (axisIndex == 0 ? own.maximum.x : own.maximum.z) + radius + 2;
          if (std::abs(d) < .00001f) {
            if (p < lo || p > hi)
              far = -1;
          } else {
            float a = (lo - p) / d, b = (hi - p) / d;
            if (a > b)
              std::swap(a, b);
            near = std::max(near, a);
            far = std::min(far, b);
          }
        }
        if (far >= near && far > 0) {
          // Prefer the authored endpoint, then a closer standing point when
          // that endpoint extends into a wall. Both routes are swept.
          candidate = center + direction * std::max(length, far);
          if (!safe(candidate) && far < length)
            candidate = center + direction * far;
        }
      }
    }
    if (safe(candidate)) {
      exits.push_back(candidate);
    }
  }
  // Unrestricted props can always reuse a still-clear approach, including a
  // diagonal gap between furniture. Directional tutorial exits stay authored.
  if (exits.empty() && authored && exitMask == 15 && (entry || occupied)) {
    const Vector3 candidate = entry ? *entry : entryPosition;
    if (safe(candidate))
      exits.push_back(candidate);
  }
  return exits;
}

bool HideTableComponent::FindExit(float viewYaw, const Vector3 &,
                                  const GameplaySpace &space, Vector3 &exit,
                                  bool forced, float radius,
                                  float height) const {
  const auto exits = AvailableExits(space, radius, height);
  const Vector3 facing = PrototypeMath::Direction(viewYaw);
  const auto score = [&](const Vector3 &candidate) {
    return (candidate - center).Dot(facing) /
           (std::max)(1.0f, PrototypeMath::Distance(candidate, center));
  };
  if (!exits.empty()) {
    exit = *std::max_element(
        exits.begin(), exits.end(),
        [&](const auto &a, const auto &b) { return score(a) < score(b); });
    return true;
  }
  if (forced && broken && space.IsFree(center, radius, height)) {
    exit = center;
    return true;
  }
  return false;
}
