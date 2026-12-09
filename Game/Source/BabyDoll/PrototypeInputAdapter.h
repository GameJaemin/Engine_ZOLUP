#pragma once

#include "PrototypeTypes.h"

#include "GameKeyBindings.h"
#include "Input/InputState.h"
#include "Input/Key.h"

struct PrototypeInputFrame {
  PrototypeCommand command;
  bool togglePause = false;
  bool toggleDiagnostics = false;
  bool leftDown = false;
  bool rightDown = false;
};

/** 수집된 물리 키를 저장된 바인딩에 따라 게임 명령으로 바꾼다. */
class PrototypeInputAdapter {
public:
  GameKeyBindings keys;
  Key Use(bool solo) const { return keys.Use(solo); }

  PrototypeInputFrame Read(const InputState &input, bool solo = false,
                           bool wasd = false) const;
};
