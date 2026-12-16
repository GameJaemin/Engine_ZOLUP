#pragma once
#include "HudRoot.h"
#include "BodyHeartVisual.h"
#include "HeartMonitorHud.h"
#include "RadioSubtitleHud.h"
#include <array>
struct PlayerGameHud {
  PlayerGameHud();
  BabyDoll::HudRoot root;
  BabyDoll::BodyHeartVisual bodyHeart;
  BabyDoll::HeartMonitorHud heartMonitor;
  // 라디오 자막 새 모양. 개발자 도구 '옛 HUD 화면'이면 아래 radio 한 칸(옛 모양)을 쓴다.
  BabyDoll::RadioSubtitleHud radioSubtitle;
  BabyDoll::HudRoot::Text held, subtitle, radio, respawn, objective,
      rearTitle, rearDistance, exitArrow, toast, movement;
  // 숨는 중 화면 외곽 검은 그라데이션. 다른 HUD보다 먼저 만들어 뒤에 그린다.
  BabyDoll::HudRoot::Image hideShade;
  std::array<BabyDoll::HudRoot::Image, 2> feet, errors;
  std::array<BabyDoll::HudRoot::Text, 2> footLabels;
  std::array<BabyDoll::HudRoot::Image, 16> crosshair;
  BabyDoll::HudRoot::Panel card, rear;
  BabyDoll::HudRoot::Image cardIcon;
  // Rear camera video inside the rear panel, drawn from its capture target.
  BabyDoll::HudRoot::Image rearVideo;
  BabyDoll::HudRoot::Text cardText;
  std::string lastSubtitle;
  float subtitleSince = -100, fade = 0, cardSince = -100, hideShadeAlpha = 0;
  int lastCard = 0;
};
