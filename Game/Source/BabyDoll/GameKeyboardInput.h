#pragma once
#include "Input/InputState.h"
#include <array>
#include <memory>

// Game controls use physical PC scan codes; IME text composition stays
// separate.
class GameKeyboardState {
public:
  void Record(unsigned short scan, bool extended, bool released);
  void ReleaseAll();
  InputState Read(const InputState &mouse);

private:
  InputState state;
  std::array<bool, 512> down{};
};

class GameKeyboardInput {
public:
  GameKeyboardInput();
  ~GameKeyboardInput();
  GameKeyboardInput(const GameKeyboardInput &) = delete;
  GameKeyboardInput &operator=(const GameKeyboardInput &) = delete;
  bool Attach(void *window);
  InputState Read(const InputState &legacy);

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
