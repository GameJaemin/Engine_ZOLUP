#include "HudProjection.h"
#include "Component/CameraComponent.h"
#include <cmath>
namespace BabyDoll {
std::optional<Vector2> ProjectToHud(CameraComponent &camera, Vector3 source) {
  CameraViewInfo view;
  Matrix4x4 projection;
  if (!camera.GetCameraViewInfo(view) ||
      !view.CalculateProjectionMatrix(1920.f / 1080, projection))
    return {};
  const auto m = view.CalculateViewMatrix() * projection;
  float w = source.x * m.m[0][3] + source.y * m.m[1][3] + source.z * m.m[2][3] +
            m.m[3][3];
  if (w <= .01f)
    return {};
  float x = (source.x * m.m[0][0] + source.y * m.m[1][0] +
             source.z * m.m[2][0] + m.m[3][0]) /
            w,
        y = (source.x * m.m[0][1] + source.y * m.m[1][1] +
             source.z * m.m[2][1] + m.m[3][1]) /
            w;
  if (std::abs(x) > .94f || std::abs(y) > .9f)
    return {};
  return Vector2{(x + 1) * 960, (1 - y) * 540};
}
} // namespace BabyDoll
