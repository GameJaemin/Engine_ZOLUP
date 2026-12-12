#include "SoundRingOcclusion.h"

#include "Camera/CameraViewInfo.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Vector3.h"
#include <algorithm>
#include <cmath>

void AppendSoundRingOcclusion(std::string &shaderPath, std::vector<float> &parameters,
                              const CameraViewInfo &view, const Vector3 &center,
                              float radius, const Vector3 &color, float opacity,
                              int style) {
  if (style == 3 || radius <= 1.f || opacity <= 0.f ||
      view.projectionMode != CameraProjectionMode::Perspective)
    return;
  // 맵 Play는 카메라의 단일 후처리를 쓰므로 추격 효과와 같은 패스에 합성한다.
  if (shaderPath.empty()) {
    shaderPath = "Game/Content/BabyDoll/Shaders/ChaseView_PS.hlsl";
    parameters = {0, 0, 0};
  }
  auto &values = parameters;
  values.resize(3);
  values.push_back(float(std::clamp(style, 0, 2) + 1));
  const auto axes = Matrix4x4::CreateFromQuaternion(view.rotation);
  const float tanHalf = std::tan(view.verticalFovDegrees * .00872664626f);
  values.insert(values.end(), {
      center.x, center.y, center.z, radius,
      color.x, color.y, color.z, std::clamp(opacity, 0.f, 1.f) * .45f,
      view.position.x, view.position.y, view.position.z, tanHalf,
      axes.m[0][0], axes.m[0][1], axes.m[0][2], view.nearClipDistance,
      axes.m[1][0], axes.m[1][1], axes.m[1][2], view.farClipDistance,
      axes.m[2][0], axes.m[2][1], axes.m[2][2], 0.f});
}
