#pragma once
#include "Input/Key.h"
#include <array>
#include <string>
struct GameKeyBindings {
  enum Action {
    LeftFoot,
    CoopRightFoot,
    SoloRightFoot,
    CoopUse,
    SoloUse,
    Forward,
    Back,
    Left,
    Right,
    Sprint,
    Count
  };
  std::array<Key, Count> values{Key::S,          Key::Period, Key::D, Key::T,
                                Key::MouseRight, Key::W,      Key::S, Key::A,
                                Key::D,          Key::Shift};
  Key operator[](Action action) const { return values[action]; }
  Key RightFoot(bool solo) const {
    return values[solo ? SoloRightFoot : CoopRightFoot];
  }
  Key Use(bool solo) const { return values[solo ? SoloUse : CoopUse]; }
  bool Valid() const;
  bool Assign(Action action, Key key);
  static bool Allowed(Key key);
  static const char *ActionName(int action);
  static std::string Name(Key key);
  std::string Feet(bool solo) const;
  std::string Movement() const;
};
