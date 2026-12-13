#pragma once
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include <optional>
class CameraComponent;
namespace BabyDoll {
/** 월드 위치를 화면 캔버스 좌표(왼쪽 위 앵커 기준)로 옮긴다. canvas는
 * HudRoot::CanvasSize()이며 그 비율로 투영해 실제 화면과 맞춘다. 카메라
 * 뒤이거나 화면 가장자리 밖이면 값이 없다. */
std::optional<Vector2> ProjectToHud(CameraComponent &camera, Vector3 source,
                                    Vector2 canvas);
} // namespace BabyDoll
