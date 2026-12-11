#pragma once
#include "HudRoot.h"
#include "BodyHeartVisual.h"
#include <array>
struct PlayerGameHud {
  PlayerGameHud();
  BabyDoll::HudRoot root;
  BabyDoll::BodyHeartVisual bodyHeart;
  BabyDoll::HudRoot::Text bpm, held, subtitle, radio, respawn, objective,
      rearTitle, rearDistance, exitArrow, toast, movement;
  std::array<BabyDoll::HudRoot::Image, 2> feet, errors;
  std::array<BabyDoll::HudRoot::Text, 2> footLabels;
  std::array<BabyDoll::HudRoot::Image, 64> ecg;
  std::array<BabyDoll::HudRoot::Image, 16> crosshair;
  BabyDoll::HudRoot::Panel card, rear;
  BabyDoll::HudRoot::Image cardIcon;
  BabyDoll::HudRoot::Text cardText;
  std::string lastSubtitle;
  float subtitleSince = -100, fade = 0, cardSince = -100;
  int lastCard = 0;
};
