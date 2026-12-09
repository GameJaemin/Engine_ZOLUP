#pragma once
#include "HudRoot.h"
#include <array>
struct PlayerModalHud {
  PlayerModalHud();
  BabyDoll::HudRoot root;
  BabyDoll::HudRoot::Panel panel;
  BabyDoll::HudRoot::Text title, body, status, hint;
  std::array<BabyDoll::HudRoot::Text, 64> labels;
  std::array<BabyDoll::HudRoot::Image, 64> boxes;
  std::array<BabyDoll::HudRoot::Image, 512> points;
  BabyDoll::HudRoot::Image marker, ball, target, tracking;
  int floor = -1;
};
