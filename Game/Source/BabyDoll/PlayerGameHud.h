#pragma once
#include "HudRoot.h"
#include "BodyHeartVisual.h"
#include "HeartMonitorHud.h"
#include "NavGuideHud.h"
#include "RadioSubtitleHud.h"
#include <array>
struct PlayerGameHud {
  PlayerGameHud();
  BabyDoll::HudRoot root;
  BabyDoll::BodyHeartVisual bodyHeart;
  BabyDoll::HeartMonitorHud heartMonitor;
  // 라디오 자막(거리별 크기, 검은 외곽선).
  BabyDoll::RadioSubtitleHud radioSubtitle;
  // 길 안내 마커와 거리(개발자 도구 "길 안내 표시").
  BabyDoll::NavGuideHud navGuide;
  BabyDoll::HudRoot::Text held, subtitle, respawn, objective, exitArrow, toast, movement;
  // 숨는 중 화면 외곽 검은 그라데이션. 다른 HUD보다 먼저 만들어 뒤에 그린다.
  BabyDoll::HudRoot::Image hideShade;
  std::array<BabyDoll::HudRoot::Image, 2> errors;
  std::array<BabyDoll::HudRoot::Image, 16> crosshair;
  BabyDoll::HudRoot::Panel card;
  BabyDoll::HudRoot::Image cardIcon;
  BabyDoll::HudRoot::Text cardText;
  std::string lastSubtitle;
  float subtitleSince = -100, fade = 0, cardSince = -100, hideShadeAlpha = 0;
  int lastCard = 0;
};
