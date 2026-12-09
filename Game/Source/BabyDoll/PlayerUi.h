#pragma once
#include "Core/Math/Transform.h"
#include "GameKeyBindings.h"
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
  std::array<BabyDoll::HudRoot::Text, 7> rows;
  std::array<BabyDoll::HudRoot::Text, 6> keyLabels;
  std::array<BabyDoll::HudRoot::Image, 6> keys;
  std::array<BabyDoll::HudRoot::Image, 2> sliderTracks, sliderHandles;
  int screen = 0, selected = 0, context = -1;
  float volume = 1, sensitivity = .1f;
  bool disableAssist = false, loaded = false;
  bool soloControls = false, soloWasd = false;
  GameKeyBindings bindings;
  int captureBinding = -1;
  std::string bindingMessage;
  // Physical Game view size. Auto fills the available editor Play area.
  int resolution = 0;
  static constexpr std::array<std::array<int, 2>, 5> Resolutions{
      {{0, 0}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}}};
  std::string settingsPath = "Game/Saved/BabyDoll/Settings.json";
  float transition = 0, transitionDuration = 1.8f;
  Transform transitionFrom;
  float fromFov = 80;
  void Load();
  bool Save() const;
};
