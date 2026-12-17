#pragma once
#include "../Common/WidgetScreen.h"
#include "Core/Math/Vector2.h"
#include <optional>

class InputState;
class TextBlock;
class Widget;
class World;

namespace BabyDoll::WidgetLogic {
class CreditsView {
public:
  enum class InputResult { Unhandled, Blocked, Toggled };

  CreditsView();
  ~CreditsView();
  CreditsView(const CreditsView &) = delete;
  CreditsView &operator=(const CreditsView &) = delete;

  void Show(World *world, float fade, float elapsed, const std::optional<Vector2> &cursor);
  void Hide();
  InputResult HandleInput(const InputState &input, const std::optional<Vector2> &cursor);

private:
  bool Bind();

  WidgetScreen buttonScreen, overlay;
  Widget *openButton = nullptr, *closeButton = nullptr;
  TextBlock *openLabel = nullptr, *closeLabel = nullptr;
  bool open = false;
  float opacity = 0;
};
} // namespace BabyDoll::WidgetLogic
