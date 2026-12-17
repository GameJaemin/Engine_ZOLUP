#include "NavGuideHud.h"

#include "Camera/CameraViewInfo.h"
#include "Component/CameraComponent.h"
#include "Core/Math/Matrix4x4.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace BabyDoll {
namespace {
const char *MarkerImage() { return "Game/Content/BabyDoll/UI/nav_marker.png"; }
const char *ShadowImage() { return "Game/Content/BabyDoll/UI/nav_marker_shadow.png"; }
// 마커 색(옅은 민트 흰색)과 크기. 가까울수록 아주 조금 커진다.
const Vector3 MarkerColor{.86f, .98f, .95f};
const Vector3 Black{0, 0, 0};
constexpr float NearSize = 30, FarSize = 22, EdgeMargin = 60, TextSize = 15;
// 글자 그림자 자리(px): 오른쪽 아래로 진하게, 나머지는 옅게 둘러 외곽선처럼 보이게 한다.
constexpr float ShadowOffsets[4][2] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};
} // namespace

void NavGuideHud::Build(HudRoot &root) {
  shadow = root.AddImage();
  marker = root.AddImage();
  for (auto &t : distanceShadow)
    t = root.AddText(TextSize);
  distance = root.AddText(TextSize);
}

void NavGuideHud::Hide(HudRoot &root) {
  root.Set(shadow, ShadowImage(), {}, {1, 1}, {}, 0);
  root.Set(marker, MarkerImage(), {}, {1, 1}, {}, 0);
  for (auto &t : distanceShadow)
    root.Set(t, "", {}, {}, {}, 0);
  root.Set(distance, "", {}, {}, {}, 0);
}

void NavGuideHud::Draw(HudRoot &root, CameraComponent &camera, Vector3 target,
                       float distanceCm, float alpha) {
  CameraViewInfo view;
  const Vector2 canvas = root.CanvasSize();
  if (alpha <= 0 || !camera.GetCameraViewInfo(view)) {
    Hide(root);
    return;
  }
  Vector2 p;
  const bool projected = view.ProjectWorldToScreen(target, canvas, p);
  const Vector2 center{canvas.x * .5f, canvas.y * .5f};
  const Vector2 half{center.x - EdgeMargin, center.y - EdgeMargin};
  bool inside = projected && std::abs(p.x - center.x) <= half.x &&
                std::abs(p.y - center.y) <= half.y;
  if (!inside) {
    // 화면 밖이나 카메라 뒤: 카메라 기준 좌우·위아래 방향으로 가장자리에 붙인다.
    const Vector3 local = view.CalculateViewMatrix().TransformPoint(target);
    float dx = local.x, dy = -local.y;
    if (projected && local.z > 0) {
      dx = p.x - center.x;
      dy = p.y - center.y;
    } else if (local.z <= 0) {
      // 등 뒤: 아래쪽 가장자리로 보내 "뒤로 돌아라"로 읽히게 한다.
      dy = std::abs(dy) + std::abs(dx) * .3f + 1;
    }
    if (std::abs(dx) < .001f && std::abs(dy) < .001f)
      dy = 1;
    const float scale = (std::min)(half.x / (std::max)(std::abs(dx), .001f),
                                   half.y / (std::max)(std::abs(dy), .001f));
    p = {center.x + dx * scale, center.y + dy * scale};
  }
  const float meters = distanceCm / 100;
  const float near = std::clamp(1 - (meters - 2) / 18, 0.f, 1.f);
  const float size = FarSize + (NearSize - FarSize) * near;
  // 화면 밖(가장자리)에 붙은 마커는 조금 흐리게 해 "저쪽"임을 알린다.
  const float a = alpha * (inside ? 1.f : .65f);
  const float pad = size * .35f; // 그림자는 마커보다 넓게 번진다
  root.Set(shadow, ShadowImage(), {p.x - size / 2 - pad, p.y - size / 2 - pad},
           {size + pad * 2, size + pad * 2}, {}, a * .45f, Black);
  root.Set(marker, MarkerImage(), {p.x - size / 2, p.y - size / 2}, {size, size}, {},
           a * .95f, MarkerColor);
  // 거리는 정수 m로 단정하게 (1m 아래는 1m).
  char text[32];
  std::snprintf(text, sizeof text, "%d m", (std::max)(1, int(std::lround(meters))));
  const Vector2 at{p.x, p.y + size / 2 + 4};
  for (int i = 0; i < 4; ++i)
    root.Set(distanceShadow[i], text, {at.x + ShadowOffsets[i][0], at.y + ShadowOffsets[i][1]}, {},
             {.5f, 0}, a * (i == 0 ? .7f : .35f), Black);
  root.Set(distance, text, at, {}, {.5f, 0}, a * .92f, MarkerColor);
}
} // namespace BabyDoll
