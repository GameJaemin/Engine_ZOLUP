#pragma once
#include "HudRoot.h"
#include <array>
struct PlayerModalHud {
  PlayerModalHud();
  // 지도·패널 모달은 1920×1080 한 장으로 짰으므로 화면 가운데 아트보드에 놓는다.
  BabyDoll::HudRoot root{BabyDoll::HudRoot::Layout::Artboard};
  BabyDoll::HudRoot::Panel panel;
  BabyDoll::HudRoot::Text title, body, status, hint;
  std::array<BabyDoll::HudRoot::Text, 64> labels;
  std::array<BabyDoll::HudRoot::Image, 64> boxes;
  std::array<BabyDoll::HudRoot::Image, 512> points;
  BabyDoll::HudRoot::Image marker, ball, target, tracking;
  int floor = -1;
};
