#include "GameplaySpace.h"
#include "LayerNavigation.h"

#include <functional>
#include <limits>
#include <queue>
#include <utility>

void PrototypeObstacle::ToFootprint(float x, float z, float &fx,
                                    float &fz) const {
  if (!turned) {
    fx = x;
    fz = z;
    return;
  }
  ToFootprintDirection(x - (minimum.x + maximum.x) * .5f,
                       z - (minimum.z + maximum.z) * .5f, fx, fz);
}

void PrototypeObstacle::ToFootprintDirection(float x, float z, float &fx,
                                             float &fz) const {
  if (!turned) {
    fx = x;
    fz = z;
    return;
  }
  // 로컬 +X = (axisX, axisZ), 로컬 +Z = (-axisZ, axisX) (위쪽 축 회전).
  fx = x * axisX + z * axisZ;
  fz = -x * axisZ + z * axisX;
}

void PrototypeObstacle::FromFootprintDirection(float fx, float fz, float &x,
                                               float &z) const {
  if (!turned) {
    x = fx;
    z = fz;
    return;
  }
  x = fx * axisX - fz * axisZ;
  z = fx * axisZ + fz * axisX;
}

void PrototypeObstacle::SetTurnedBox(const Matrix4x4 &matrix,
                                     const Vector3 &center,
                                     const Vector3 &half) {
  const Vector3 origin = matrix.TransformPoint(center);
  const Vector3 x = matrix.TransformPoint(center + Vector3{1, 0, 0}) - origin;
  const Vector3 y = matrix.TransformPoint(center + Vector3{0, 1, 0}) - origin;
  const Vector3 z = matrix.TransformPoint(center + Vector3{0, 0, 1}) - origin;
  const float lx = std::sqrt(x.x * x.x + x.z * x.z),
              lz = std::sqrt(z.x * z.x + z.z * z.z);
  const float ly = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
  // 기울었거나(로컬 축이 위아래로 섞임) 비어 있으면 감싸는 월드 경계 그대로 쓴다.
  if (lx < 1e-4f || lz < 1e-4f || ly < 1e-4f || std::abs(x.y) > 1e-3f * lx ||
      std::abs(z.y) > 1e-3f * lz || y.y < .999f * ly)
    return;
  const float ax = x.x / lx, az = x.z / lx;
  // 로컬 +Z가 로컬 +X를 위쪽 축으로 90° 돌린 방향이어야 한다(뒤집힌 배치는 제외).
  if (std::abs(z.x / lz + az) > 1e-3f || std::abs(z.z / lz - ax) > 1e-3f)
    return;
  // 90° 단위 회전이면 월드 경계가 곧 박스다.
  if ((std::min)(std::abs(ax), std::abs(az)) < 1e-3f)
    return;
  turned = true;
  axisX = ax;
  axisZ = az;
  halfX = std::abs(half.x) * lx;
  halfZ = std::abs(half.z) * lz;
}

bool GameplaySpace::IsFree(const Vector3 &position, float radius,
                           float height) const {
  if (std::abs(position.x) > halfWidth - radius ||
      std::abs(position.z) > halfDepth - radius) {
    return false;
  }
  for (const auto &patch : groundPatches) {
    if (patch.steps <= 0)
      continue;
    Vector3 closest{std::clamp(position.x, patch.minimum.x, patch.maximum.x),
                    position.y,
                    std::clamp(position.z, patch.minimum.z, patch.maximum.z)};
    const float dx = position.x - closest.x, dz = position.z - closest.z;
    if (dx * dx + dz * dz >= radius * radius ||
        patch.Height(closest) <= position.y + 25.0f)
      continue;
    // Support at the player's feet permits normal stair climbing. Below the
    // flight, use the lowest tread over the body footprint as the overhead
    // clearance.
    closest.z = std::clamp(
        position.z + (patch.endHeight >= patch.startHeight ? -radius : radius),
        patch.minimum.z, patch.maximum.z);
    const float underside = patch.Height(closest) - patch.treadThickness;
    if (position.y + height > underside)
      return false;
  }
  for (const PrototypeObstacle &obstacle : obstacles) {
    if (!obstacle.enabled || obstacle.groundOnly ||
        (obstacle.passHeight > 0.0f && height <= obstacle.passHeight) ||
        position.y + height <= obstacle.minimum.y ||
        position.y >= obstacle.maximum.y) {
      continue;
    }
    float px, pz;
    obstacle.ToFootprint(position.x, position.z, px, pz);
    const float dx = px - std::clamp(px, obstacle.FootprintLowX(),
                                     obstacle.FootprintHighX());
    const float dz = pz - std::clamp(pz, obstacle.FootprintLowZ(),
                                     obstacle.FootprintHighZ());
    if (dx * dx + dz * dz < radius * radius) {
      return false;
    }
  }
  return true;
}

bool GameplaySpace::CanTraverse(const Vector3 &start, const Vector3 &end,
                                float radius, float height) const {
  if (!groundPatches.empty()) {
    float ground = start.y;
    const int samples =
        (std::max)(1, static_cast<int>(std::ceil(
                          PrototypeMath::Distance(start, end) / 15.0f)));
    for (int index = 1; index <= samples; ++index) {
      Vector3 point =
          Vector3::Lerp(start, end, static_cast<float>(index) / samples);
      const auto support = GroundHeight(point, ground);
      if (!support) {
        return false;
      }
      point.y = ground = *support;
      if (!IsFree(point, radius, height)) {
        return false;
      }
    }
    if (std::abs(ground - end.y) >= 25.f)
      return false;
    if (std::abs(start.y - end.y) > 1.f)
      return true;
    // Sweep a circle along flat ground. Sparse support samples can miss wall
    // corners; a square-expanded box would incorrectly reject round corners.
    if (!IsFree(start, radius, height) || !IsFree(end, radius, height))
      return false;
    const Vector3 ray{end.x - start.x, 0, end.z - start.z};
    const float length2 = ray.Dot(ray);
    for (const auto &o : obstacles) {
      if (!o.enabled || o.groundOnly ||
          (o.passHeight > 0 && height <= o.passHeight) ||
          start.y + height <= o.minimum.y || start.y >= o.maximum.y)
        continue;
      // 돌린 박스는 그 박스 로컬 좌표에서 검사한다(거리는 회전해도 같다).
      float sx, sz, rx, rz;
      o.ToFootprint(start.x, start.z, sx, sz);
      o.ToFootprintDirection(ray.x, ray.z, rx, rz);
      float enter = 0, leave = 1;
      bool intersects = true;
      for (int axis : {0, 2}) {
        float p = axis == 0 ? sx : sz, d = axis == 0 ? rx : rz,
              lo = axis == 0 ? o.FootprintLowX() : o.FootprintLowZ(),
              hi = axis == 0 ? o.FootprintHighX() : o.FootprintHighZ();
        if (std::abs(d) < .00001f) {
          if (p < lo || p > hi) {
            intersects = false;
            break;
          }
        } else {
          float a = (lo - p) / d, b = (hi - p) / d;
          if (a > b)
            std::swap(a, b);
          enter = std::max(enter, a);
          leave = std::min(leave, b);
          if (enter > leave) {
            intersects = false;
            break;
          }
        }
      }
      if (intersects)
        return false;
      for (float x : {o.FootprintLowX(), o.FootprintHighX()})
        for (float z : {o.FootprintLowZ(), o.FootprintHighZ()}) {
          const float cx = x - sx, cz = z - sz;
          float t = length2 > .0001f
                        ? std::clamp((cx * rx + cz * rz) / length2, 0.f, 1.f)
                        : 0;
          const float gx = cx - rx * t, gz = cz - rz * t;
          if (gx * gx + gz * gz < radius * radius - .001f)
            return false;
        }
    }
    return true;
  }
  if (!IsFree(start, radius, height) || !IsFree(end, radius, height)) {
    return false;
  }
  for (const PrototypeObstacle &obstacle : obstacles) {
    if (!obstacle.enabled || obstacle.groundOnly ||
        (obstacle.passHeight > 0.0f && height <= obstacle.passHeight) ||
        start.y + height <= obstacle.minimum.y ||
        start.y >= obstacle.maximum.y) {
      continue;
    }
    float nearTime = 0.0f;
    float farTime = 1.0f;
    float origin[2], delta[2];
    obstacle.ToFootprint(start.x, start.z, origin[0], origin[1]);
    obstacle.ToFootprintDirection(end.x - start.x, end.z - start.z, delta[0],
                                  delta[1]);
    const float minimum[]{obstacle.FootprintLowX() - radius,
                          obstacle.FootprintLowZ() - radius};
    const float maximum[]{obstacle.FootprintHighX() + radius,
                          obstacle.FootprintHighZ() + radius};
    bool hit = true;
    for (int axis = 0; axis < 2; ++axis) {
      if (std::abs(delta[axis]) < 0.00001f) {
        if (origin[axis] < minimum[axis] || origin[axis] > maximum[axis]) {
          hit = false;
          break;
        }
        continue;
      }
      float first = (minimum[axis] - origin[axis]) / delta[axis];
      float last = (maximum[axis] - origin[axis]) / delta[axis];
      if (first > last) {
        std::swap(first, last);
      }
      nearTime = (std::max)(nearTime, first);
      farTime = (std::min)(farTime, last);
      if (nearTime > farTime) {
        hit = false;
        break;
      }
    }
    if (hit) {
      return false;
    }
  }
  return true;
}

Vector3 GameplaySpace::Move(const Vector3 &position,
                            const Vector3 &displacement, float radius,
                            float height) const {
  Vector3 result = position;
  const int count = (std::max)(
      1, static_cast<int>(
             std::ceil(PrototypeMath::Length(displacement) / (radius * 0.4f))));
  const Vector3 step = displacement / static_cast<float>(count);
  for (int index = 0; index < count; ++index) {
    Vector3 desired = result + step;
    if (!groundPatches.empty()) {
      const auto ground = GroundHeight(desired, result.y);
      if (!ground) {
        continue;
      }
      desired.y = *ground;
    }
    if (IsFree(desired, radius, height)) {
      result = desired;
      continue;
    }
    const Vector3 before = result;
    // 축 미끄러짐도 경사 바닥 높이를 다시 맞춘다. 안 그러면 경사로 옆 벽을 따라갈 때 수평으로 떠서 걸린다.
    const auto trySlide = [&](Vector3 slide) {
      if (!groundPatches.empty()) {
        const auto ground = GroundHeight(slide, result.y);
        if (!ground)
          return;
        slide.y = *ground;
      }
      if (IsFree(slide, radius, height))
        result = slide;
    };
    trySlide({desired.x, result.y, result.z});
    trySlide({result.x, result.y, desired.z});
    if (result.x != before.x || result.z != before.z)
      continue;
    // 비스듬한 면에 막히면 월드 축 미끄러짐이 둘 다 막힐 수 있다. 막은 돌린 박스의 면을 따라 미끄러진다.
    for (const PrototypeObstacle &o : obstacles) {
      if (!o.turned || !o.enabled || o.groundOnly ||
          (o.passHeight > 0.0f && height <= o.passHeight) ||
          desired.y + height <= o.minimum.y || desired.y >= o.maximum.y)
        continue;
      float px, pz;
      o.ToFootprint(desired.x, desired.z, px, pz);
      const float nx = px - std::clamp(px, o.FootprintLowX(), o.FootprintHighX()),
                  nz = pz - std::clamp(pz, o.FootprintLowZ(), o.FootprintHighZ());
      const float n2 = nx * nx + nz * nz;
      if (n2 >= radius * radius || n2 < 1e-6f)
        continue;
      float sx, sz;
      o.ToFootprintDirection(step.x, step.z, sx, sz);
      const float along = (sx * -nz + sz * nx) / n2;
      float wx, wz;
      o.FromFootprintDirection(-nz * along, nx * along, wx, wz);
      Vector3 slide{before.x + wx, before.y, before.z + wz};
      if (!groundPatches.empty()) {
        const auto ground = GroundHeight(slide, before.y);
        if (!ground)
          break;
        slide.y = *ground;
      }
      if (IsFree(slide, radius, height))
        result = slide;
      break;
    }
  }
  return result;
}

float GameplaySpace::CameraDistance(
    const Vector3 &origin, const Vector3 &direction, float distance,
    float radius, std::optional<std::size_t> ignoredObstacle, float ignoreThinner) const {
  float available = distance;
  for (std::size_t index = 0; index < obstacles.size(); ++index) {
    if (ignoredObstacle && *ignoredObstacle == index) {
      continue;
    }
    const PrototypeObstacle &obstacle = obstacles[index];
    if (!obstacle.enabled || obstacle.passHeight > 0.0f) {
      continue;
    }
    if (ignoreThinner > 0.0f &&
        obstacle.FootprintHighX() - obstacle.FootprintLowX() < ignoreThinner &&
        obstacle.FootprintHighZ() - obstacle.FootprintLowZ() < ignoreThinner) {
      continue;
    }
    float nearTime = 0.0f;
    float farTime = available;
    float origins[3]{0, origin.y, 0};
    float directions[3]{0, direction.y, 0};
    obstacle.ToFootprint(origin.x, origin.z, origins[0], origins[2]);
    obstacle.ToFootprintDirection(direction.x, direction.z, directions[0],
                                  directions[2]);
    const float minimum[3]{obstacle.FootprintLowX() - radius,
                           obstacle.minimum.y - radius,
                           obstacle.FootprintLowZ() - radius};
    const float maximum[3]{obstacle.FootprintHighX() + radius,
                           obstacle.maximum.y + radius,
                           obstacle.FootprintHighZ() + radius};
    bool hit = true;
    for (int axis = 0; axis < 3; ++axis) {
      if (std::abs(directions[axis]) < 0.00001f) {
        if (origins[axis] < minimum[axis] || origins[axis] > maximum[axis]) {
          hit = false;
          break;
        }
        continue;
      }
      float first = (minimum[axis] - origins[axis]) / directions[axis];
      float last = (maximum[axis] - origins[axis]) / directions[axis];
      if (first > last) {
        std::swap(first, last);
      }
      nearTime = (std::max)(nearTime, first);
      farTime = (std::min)(farTime, last);
      if (nearTime > farTime) {
        hit = false;
        break;
      }
    }
    if (hit && farTime >= 0.0f) {
      available = (std::min)(available, (std::max)(0.0f, nearTime - 4.0f));
    }
  }
  return available;
}

std::vector<Vector3> GameplaySpace::FindPath(const Vector3 &start,
                                             const Vector3 &destination,
                                             float radius, float height) const {
  if (!groundPatches.empty()) {
    return FindLayeredPath(*this, start, destination, radius, height);
  }
  constexpr float CellSize = 100.0f;
  const int width = static_cast<int>(2.0f * halfWidth / CellSize) + 1;
  const int depth = static_cast<int>(2.0f * halfDepth / CellSize) + 1;
  const int total = width * depth;
  const std::function<Vector3(int)> point = [&](int id) {
    return Vector3{(id % width) * CellSize - halfWidth, 0.0f,
                   (id / width) * CellSize - halfDepth};
  };
  const std::function<int(const Vector3 &)> cell =
      [&](const Vector3 &position) {
        return std::clamp(static_cast<int>(
                              std::round((position.z + halfDepth) / CellSize)),
                          0, depth - 1) *
                   width +
               std::clamp(static_cast<int>(
                              std::round((position.x + halfWidth) / CellSize)),
                          0, width - 1);
      };
  int first = cell(start);
  int last = cell(destination);
  // 목표가 테이블 아래라면 그 자리에 침투하지 않고 가장 가까운 접근 가능한 칸을
  // 고른다.
  const std::function<int(int, const Vector3 &)> nearestFree =
      [&](int candidate, const Vector3 &desired) {
        if (IsFree(point(candidate), radius, height)) {
          return candidate;
        }
        float best = (std::numeric_limits<float>::max)();
        int selected = -1;
        for (int id = 0; id < total; ++id) {
          if (!IsFree(point(id), radius, height)) {
            continue;
          }
          const float distance = PrototypeMath::Distance(point(id), desired);
          if (distance < best) {
            best = distance;
            selected = id;
          }
        }
        return selected;
      };
  first = nearestFree(first, start);
  last = nearestFree(last, destination);
  if (first < 0 || last < 0) {
    return {};
  }
  std::vector<float> costs(total, (std::numeric_limits<float>::max)());
  std::vector<int> parents(total, -1);
  std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>,
                      std::greater<std::pair<float, int>>>
      open;
  costs[first] = 0.0f;
  open.push({0.0f, first});
  while (!open.empty()) {
    const int current = open.top().second;
    open.pop();
    if (current == last) {
      break;
    }
    const int cx = current % width;
    const int cz = current / width;
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dx = -1; dx <= 1; ++dx) {
        if ((dx == 0 && dz == 0) || cx + dx < 0 || cx + dx >= width ||
            cz + dz < 0 || cz + dz >= depth) {
          continue;
        }
        const int next = (cz + dz) * width + cx + dx;
        if (!IsFree(point(next), radius, height)) {
          continue;
        }
        if (dx != 0 && dz != 0 &&
            (!IsFree(point(cz * width + cx + dx), radius, height) ||
             !IsFree(point((cz + dz) * width + cx), radius, height))) {
          continue;
        }
        const float cost =
            costs[current] + (dx != 0 && dz != 0 ? 1.414214f : 1.0f) * CellSize;
        if (cost >= costs[next]) {
          continue;
        }
        costs[next] = cost;
        parents[next] = current;
        open.push(
            {cost + PrototypeMath::Distance(point(next), point(last)), next});
      }
    }
  }
  if (first != last && parents[last] < 0) {
    return {};
  }
  std::vector<Vector3> path;
  for (int id = last; id != first; id = parents[id]) {
    path.push_back(point(id));
  }
  std::reverse(path.begin(), path.end());
  if (IsFree(destination, radius, height)) {
    path.push_back(destination);
  } else if (path.empty()) {
    path.push_back(point(last));
  }
  return path;
}

std::optional<float> GameplaySpace::GroundHeight(const Vector3 &point,
                                                 float previousHeight) const {
  std::optional<float> selected;
  const auto evaluateFloor = [&](const Transform &transform) {
    const auto matrix = transform.ToMatrix();
    const auto origin = matrix.TransformPoint({});
    const auto normal = (matrix.TransformPoint({0, 0, 1}) - origin)
                            .Cross(matrix.TransformPoint({1, 0, 0}) - origin);
    if (std::abs(normal.y) > 0.00001f) {
      const float height = origin.y - (normal.x * (point.x - origin.x) +
                                       normal.z * (point.z - origin.z)) /
                                          normal.y;
      Matrix4x4 inverse;
      if (std::abs(height - previousHeight) <= 25.0f &&
          matrix.GetAffineInverse(inverse)) {
        const auto local = inverse.TransformPoint({point.x, height, point.z});
        if (std::abs(local.x) <= 2200.0f && std::abs(local.z) <= 1800.0f &&
            (!selected || height > *selected))
          selected = height;
      }
    }
  };
  if (baseGroundEnabled)
    evaluateFloor(baseGroundTransform);
  for (const Transform &transform : additionalGroundFloors)
    evaluateFloor(transform);
  // Patches that meet edge to edge (one ends at x, the next starts at x) can
  // leave a float hairline that neither contains; a 1 cm seam keeps that
  // line walkable, so routes through such a doorway are not cut.
  constexpr float Seam = 1.0f;
  for (const GroundPatch &patch : groundPatches) {
    if (point.x < patch.minimum.x - Seam || point.x > patch.maximum.x + Seam ||
        point.z < patch.minimum.z - Seam || point.z > patch.maximum.z + Seam) {
      continue;
    }
    const float height = patch.Height(point);
    if (std::abs(height - previousHeight) <= 25.0f &&
        (!selected || height > *selected)) {
      selected = height;
    }
  }
  return selected;
}
