#pragma once
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include <optional>
class CameraComponent;
namespace BabyDoll {
/** 월드 위치를 1920×1080 HUD 좌표로 옮긴다. 카메라 뒤이거나 화면 가장자리
 * 밖이면 값이 없다. */
std::optional<Vector2> ProjectToHud(CameraComponent &camera, Vector3 source);
} // namespace BabyDoll
