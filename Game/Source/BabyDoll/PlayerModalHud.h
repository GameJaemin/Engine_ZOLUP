#pragma once
#include "HudRoot.h"
#include <array>
struct PlayerModalHud {
  PlayerModalHud();
  // 지도, 보안 패널, 안내문 모달은 1920x1080 한 장으로 짰으므로 화면 가운데 아트보드에 놓는다.
  BabyDoll::HudRoot root{BabyDoll::HudRoot::Layout::Artboard};
  BabyDoll::HudRoot::Panel panel;
  BabyDoll::HudRoot::Text title, body, status, hint;
  // 지도의 방 이름과 방 칸.
  std::array<BabyDoll::HudRoot::Text, 64> labels;
  std::array<BabyDoll::HudRoot::Image, 64> boxes;
  // 지도의 현재 위치 점.
  BabyDoll::HudRoot::Image marker;
  // 지도에서 보고 있는 층. -1이면 다음에 열 때 플레이어가 있는 층으로 맞춘다.
  int floor = -1;
};
