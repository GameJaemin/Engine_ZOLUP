#pragma once
#include "GameplaySpace.h"
#include <algorithm>
#include <cmath>

// Interaction zone: an item is usable while the player's body (feet to head)
// is inside the sphere of the item's interaction radius around its
// interaction point, and it lies inside the facing cone (horizontally, along
// the view yaw) of either the character or the third-person view. Camera
// pitch / exact crosshair aim is not required. Walls between the player and
// the item block it. The same result drives prompts and UseHand.
namespace InteractionAssist {
inline std::optional<float> Score(const GameplaySpace &space, Vector3 player,
                                  Vector3 forward, Vector3 target, float range,
                                  float halfAngleDegrees,
                                  std::optional<std::size_t> ownObstacle = {},
                                  std::optional<Vector3> viewOrigin = {},
                                  float bodyHeight = 120.f, bool inBox = false) {
  const auto delta = target - player;
  Vector3 flat{delta.x, 0, delta.z};
  const float flatDistance = flat.Length();
  const float outside = delta.y - std::clamp(delta.y, 0.f, bodyHeight);
  const float reach = std::sqrt(flatDistance * flatDistance + outside * outside);
  if (!inBox && reach > range)
    return {};
  forward.y = 0;
  forward = forward / (std::max)(forward.Length(), .001f);
  const auto facingFrom = [&](Vector3 origin) {
    Vector3 to{target.x - origin.x, 0, target.z - origin.z};
    const float length = to.Length();
    return length < 30 ? 1.f : to.Dot(forward) / length;
  };
  float facing = facingFrom(player);
  // The view sees what is in front of the camera only if it is also not
  // behind the character (a target between camera and player is behind it).
  if (viewOrigin && flat.Dot(forward) > -15.f)
    facing = (std::max)(facing, facingFrom(*viewOrigin));
  const float limit =
      std::cos(std::clamp(halfAngleDegrees, 10.f, 70.f) * .01745329252f);
  if (!inBox && facing < limit)
    return {};
  const Vector3 origin = player + Vector3{0, 105, 0};
  const auto sight = target - origin;
  const float length = sight.Length();
  // An item resting on a shelf can sit inside that shelf's coarse collision
  // box. Reaching the box surface is then enough: sight only has to be clear
  // up to where the ray enters the box holding the item.
  float needed = length;
  if (length > 1) {
    const Vector3 dir = sight / length;
    for (std::size_t i = 0; i < space.obstacles.size(); ++i) {
      const auto &o = space.obstacles[i];
      if ((ownObstacle && *ownObstacle == i) || !o.enabled || o.passHeight > 0)
        continue;
      float tx = 0, tz = 0, ox = 0, oz = 0, dx = 0, dz = 0;
      o.ToFootprint(target.x, target.z, tx, tz);
      if (tx < o.FootprintLowX() || tx > o.FootprintHighX() ||
          tz < o.FootprintLowZ() || tz > o.FootprintHighZ() ||
          target.y < o.minimum.y || target.y > o.maximum.y)
        continue;
      o.ToFootprint(origin.x, origin.z, ox, oz);
      o.ToFootprintDirection(dir.x, dir.z, dx, dz);
      const float org[3]{ox, origin.y, oz}, d[3]{dx, dir.y, dz};
      const float lo[3]{o.FootprintLowX(), o.minimum.y, o.FootprintLowZ()};
      const float hi[3]{o.FootprintHighX(), o.maximum.y, o.FootprintHighZ()};
      float enter = 0;
      for (int k = 0; k < 3; ++k)
        if (std::abs(d[k]) > 1e-6f) {
          const float a = (lo[k] - org[k]) / d[k], b = (hi[k] - org[k]) / d[k];
          enter = (std::max)(enter, (std::min)(a, b));
        }
      needed = (std::min)(needed, enter);
    }
  }
  if (length > 1 && space.CameraDistance(origin, sight / length, length, 0,
                                         ownObstacle) < needed - 8)
    return {};
  return facing - .15f * reach / (std::max)(range, 1.f);
}
} // namespace InteractionAssist
