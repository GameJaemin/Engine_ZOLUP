#include "HideTableComponent.h"
#include <limits>

void HideTableComponent::Enter(bool chasing, const Vector3 &entry) {
  entryPosition = entry;
  occupied = true;
  breakableOccupancy = breakable && remainingUses == 0;
  // QA AI-06: every hide uses the table up, chased or not ("여기는 이미 한 번
  // 숨었던 곳이다"). Counting only chased hides let a calm player hide in the
  // gallery exit table again and again and it never became breakable.
  (void)chasing;
  if (breakable && remainingUses > 0) {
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
  damaged = snapshot.damaged;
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

std::array<HideTableComponent::ExitCandidate, 4>
HideTableComponent::ExitCandidates(const GameplaySpace &space, float radius,
                                   float height) const {
  return Candidates(authored ? authoredExit : center + Vector3{0, 0, 230},
                    interactionPosition, exitMask, space, radius, height);
}

std::array<HideTableComponent::ExitCandidate, 4>
HideTableComponent::EntryCandidates(const GameplaySpace &space, float radius,
                                    float height) const {
  return Candidates(interactionPosition, authoredExit, entryMask, space, radius,
                    height);
}

int HideTableComponent::EntryDirection(const Vector3 &from) const {
  Vector3 axis{interactionPosition.x - center.x, 0,
               interactionPosition.z - center.z};
  Vector3 v{from.x - center.x, 0, from.z - center.z};
  if (axis.Length() < .01f || v.Length() < .01f)
    return 0;
  const float f = v.Dot(axis), r = v.Dot(Vector3{axis.z, 0, -axis.x});
  return std::abs(f) >= std::abs(r) ? (f >= 0 ? 0 : 2) : (r >= 0 ? 1 : 3);
}

bool HideTableComponent::AllowsEntryFrom(const Vector3 &from) const {
  return (entryMask & 15) == 15 || (entryMask & (1 << EntryDirection(from)));
}

std::array<HideTableComponent::ExitCandidate, 4>
HideTableComponent::Candidates(const Vector3 &anchor, const Vector3 &fallback,
                               int mask, const GameplaySpace &space,
                               float radius, float height) const {
  std::array<ExitCandidate, 4> result;
  GameplaySpace candidateSpace = space;
  if (authored && obstacleIndex < candidateSpace.obstacles.size()) {
    candidateSpace.obstacles[obstacleIndex].enabled = false;
  }
  Vector3 axis{anchor.x - center.x, 0, anchor.z - center.z};
  if (axis.Length() < .01f)
    axis = {fallback.x - center.x, 0, fallback.z - center.z};
  if (axis.Length() < .01f)
    axis = {0, 0, radius + 2};
  const auto safe = [&](const Vector3 &candidate) {
    const auto ground = candidateSpace.GroundHeight(candidate, candidate.y);
    return ground && std::abs(*ground - candidate.y) < 1.f &&
           space.IsFree(candidate, radius, height) &&
           candidateSpace.CanTraverse(center, candidate, radius, 45);
  };
  int index = 0;
  for (Vector3 offset : {axis, Vector3{axis.z, 0, -axis.x}, axis * -1.0f,
                         Vector3{-axis.z, 0, axis.x}}) {
    auto &out = result[index];
    out.allowed = (mask & (1 << index++)) != 0;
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
        // A turned body is tested in its own frame (distances are unchanged).
        float near = 0, far = std::numeric_limits<float>::max();
        float fp[2], fd[2];
        own.ToFootprint(center.x, center.z, fp[0], fp[1]);
        own.ToFootprintDirection(direction.x, direction.z, fd[0], fd[1]);
        for (int axisIndex : {0, 2}) {
          float p = fp[axisIndex / 2];
          float d = fd[axisIndex / 2];
          float lo = (axisIndex == 0 ? own.FootprintLowX()
                                     : own.FootprintLowZ()) -
                     radius - 2;
          float hi = (axisIndex == 0 ? own.FootprintHighX()
                                     : own.FootprintHighZ()) +
                     radius + 2;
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
    out.position = candidate;
    out.safe = safe(candidate);
  }
  return result;
}

std::vector<Vector3>
HideTableComponent::AvailableExits(const GameplaySpace &space, float radius,
                                   float height, const Vector3 *entry) const {
  std::vector<Vector3> exits;
  for (const auto &c : ExitCandidates(space, radius, height))
    if (c.allowed && c.safe)
      exits.push_back(c.position);
  GameplaySpace candidateSpace = space;
  if (authored && obstacleIndex < candidateSpace.obstacles.size())
    candidateSpace.obstacles[obstacleIndex].enabled = false;
  const auto safe = [&](const Vector3 &candidate) {
    const auto ground = candidateSpace.GroundHeight(candidate, candidate.y);
    return ground && std::abs(*ground - candidate.y) < 1.f &&
           space.IsFree(candidate, radius, height) &&
           candidateSpace.CanTraverse(center, candidate, radius, 45);
  };
  // Unrestricted props can always reuse a still-clear approach, including a
  // diagonal gap between furniture. Directional tutorial exits stay authored.
  if (exits.empty() && authored && exitMask == 15 && (entry || occupied)) {
    const Vector3 candidate = entry ? *entry : entryPosition;
    if (safe(candidate))
      exits.push_back(candidate);
  }
  return exits;
}

bool HideTableComponent::FindExit(float viewYaw, const Vector3 &monster,
                                  const GameplaySpace &space, Vector3 &exit,
                                  bool forced, float radius,
                                  float height) const {
  const auto exits = AvailableExits(space, radius, height);
  // A normal exit goes where the camera looks. A smashed table pushes the doll
  // out (Hide_PushOut) on the side away from Stitch, not toward him.
  Vector3 facing = PrototypeMath::Direction(viewYaw);
  Vector3 away{center.x - monster.x, 0.0f, center.z - monster.z};
  if (forced && away.Length() > 1.0f)
    facing = away / away.Length();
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
