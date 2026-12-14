#include "HudProjection.h"
#include "Component/CameraComponent.h"
#include <cmath>
namespace BabyDoll {
std::optional<Vector2> ProjectToHud(CameraComponent &camera, Vector3 source,
                                    Vector2 canvas) {
  CameraViewInfo view;
  Vector2 p;
  if (!camera.GetCameraViewInfo(view) ||
      !view.ProjectWorldToScreen(source, canvas, p))
    return {};
  // 화면 가장자리에 걸친 표시는 숨긴다(게임 규칙). 가운데가 0, 끝이 1인 거리로 비교한다.
  if (std::abs(p.x / canvas.x * 2 - 1) > .94f ||
      std::abs(p.y / canvas.y * 2 - 1) > .9f)
    return {};
  return p;
}
} // namespace BabyDoll
