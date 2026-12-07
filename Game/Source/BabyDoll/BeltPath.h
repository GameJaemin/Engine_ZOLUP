#pragma once
#include "Core/Math/Vector3.h"
#include <algorithm>
#include <cmath>

namespace BeltPath {
inline constexpr float Flat = 1.f / 12;
inline float Length(Vector3 a, Vector3 b) {
  const float horizontal = std::hypot(b.x - a.x, b.z - a.z);
  return 2 * horizontal * Flat +
         std::hypot(horizontal * (1 - 2 * Flat), b.y - a.y);
}
// Progress is distance along the belt, not the XZ fraction. Both loading zones
// are horizontal; only the middle inclines. Used by both riders and scenery.
inline Vector3 Position(Vector3 a, Vector3 b, float progress) {
  const float horizontal = std::hypot(b.x - a.x, b.z - a.z);
  if (horizontal < .001f)
    return Vector3::Lerp(a, b, std::clamp(progress, 0.f, 1.f));
  const float flat = horizontal * Flat,
              middle = std::hypot(horizontal * (1 - 2 * Flat), b.y - a.y);
  const float distance = std::clamp(progress, 0.f, 1.f) * (flat * 2 + middle);
  float xz = 0, y = 0;
  if (distance <= flat)
    xz = distance / horizontal;
  else if (distance < flat + middle) {
    y = (distance - flat) / middle;
    xz = Flat + y * (1 - 2 * Flat);
  } else {
    xz = 1 - (flat * 2 + middle - distance) / horizontal;
    y = 1;
  }
  return {a.x + (b.x - a.x) * xz, a.y + (b.y - a.y) * y,
          a.z + (b.z - a.z) * xz};
}
} // namespace BeltPath
