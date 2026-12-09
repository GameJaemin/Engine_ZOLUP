#pragma once
#include "Core/Math/Transform.h"
#include "HudRoot.h"
#include "PlayerGameHud.h"
#include "PlayerModalHud.h"
#include <array>
#include <string>
struct PlayerUi {
  PlayerUi();
  PlayerGameHud game;
  PlayerModalHud modal;
  BabyDoll::HudRoot hud;
  BabyDoll::HudRoot::Image shade;
  BabyDoll::HudRoot::Text title, notice, hint;
  std::array<BabyDoll::HudRoot::Text, 6> rows;
  std::array<BabyDoll::HudRoot::Image, 6> keys;
  std::array<BabyDoll::HudRoot::Image, 2> sliderTracks, sliderHandles;
  int screen = 0, selected = 0, context = -1;
  float volume = 1, sensitivity = .1f;
  bool disableAssist = false, loaded = false;
  bool soloControls = false, soloWasd = false;
  std::string settingsPath = "Game/Saved/BabyDoll/Settings.json";
  float transition = 0, transitionDuration = 1.8f;
  Transform transitionFrom;
  float fromFov = 80;
  void Load();
  bool Save() const;
};
