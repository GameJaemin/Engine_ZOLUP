#pragma once
#include "HudRoot.h"

#include <array>

class CameraComponent;

namespace BabyDoll {
// 길 안내 표시(개발자 도구 "길 안내 표시"): 다음에 갈 곳에 목표 마커(얇은 링 + 가운데 점)와 남은 거리(m).
// 마커와 글자 뒤에 옅은 검은 그림자를 깔아 밝은 바닥에서도 읽힌다.
// 화면 밖이나 카메라 뒤면 그 방향 화면 가장자리에 붙여 방향을 알린다.
class NavGuideHud {
public:
  void Build(HudRoot &root);
  // target은 동그라미를 띄울 월드 위치, distanceCm는 남은 거리, alpha는 페이드(0~1).
  void Draw(HudRoot &root, CameraComponent &camera, Vector3 target,
            float distanceCm, float alpha);
  void Hide(HudRoot &root);

private:
  HudRoot::Image shadow, marker;
  std::array<HudRoot::Text, 4> distanceShadow;
  HudRoot::Text distance;
};
} // namespace BabyDoll
