#pragma once
#include "GameplaySpace.h"

// Reach is measured from the player; facing is measured from the viewing
// origin. The same result drives both prompts and UseHand, including wall
// occlusion.
namespace InteractionAssist {
inline std::optional<float> Score(const GameplaySpace &space, Vector3 player,
                                  Vector3 forward, Vector3 target, float range,
                                  float halfAngleDegrees,
                                  std::optional<std::size_t> ownObstacle = {},
                                  std::optional<Vector3> viewOrigin = {}) {
  const auto delta = target - player;
  if (std::abs(delta.y) > 200)
    return {};
  Vector3 flat{delta.x, 0, delta.z};
  const float distance = flat.Length();
  if (distance > range)
    return {};
  forward.y = 0;
  forward = forward / (std::max)(forward.Length(), .001f);
  auto visible = target - viewOrigin.value_or(player);
  visible.y = 0;
  const float visibleDistance = visible.Length();
  const float facing =
      visibleDistance < 12 ? 1.f : visible.Dot(forward) / visibleDistance;
  const float alignment = facing;
  const float limit =
      std::cos(std::clamp(halfAngleDegrees, 10.f, 70.f) * .01745329252f);
  if (facing < limit)
    return {};
  const Vector3 origin = player + Vector3{0, 105, 0};
  const auto sight = target - origin;
  const float length = sight.Length();
  if (length > 1 && space.CameraDistance(origin, sight / length, length, 0,
                                         ownObstacle) < length - 8)
    return {};
  return alignment - .15f * distance / (std::max)(range, 1.f);
}
} // namespace InteractionAssist
