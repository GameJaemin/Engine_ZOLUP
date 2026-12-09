#include "PrototypeInputAdapter.h"

PrototypeInputFrame PrototypeInputAdapter::Read(const InputState &input,
                                                bool solo, bool wasd) const {
  PrototypeInputFrame frame;
  const Key useKey = Use(solo);
  for (const KeyEvent &event : input.GetFrameEvents()) {
    if (event.type != KeyEventType::Pressed) {
      continue;
    }
    if (!(solo && wasd) && event.key == keys[GameKeyBindings::LeftFoot]) {
      frame.command.feet.push_back(0);
    }
    if (!(solo && wasd) && event.key == keys.RightFoot(solo)) {
      frame.command.feet.push_back(1);
    }
    if (event.key == useKey) {
      frame.command.interact = true;
    }
    if (event.key == Key::Space) {
      frame.command.pulse = true;
      frame.command.skip = true;
    }
    if (event.key == Key::Enter) {
      frame.command.skip = true;
    }
    if (event.key == Key::Escape) {
      frame.togglePause = true;
    }
    if (event.key == Key::Tab) {
      frame.toggleDiagnostics = true;
    }
  }
  const RawMouseDelta mouse = input.GetRawMouseDelta();
  frame.command.mouseX = static_cast<float>(mouse.x);
  frame.command.mouseY = static_cast<float>(mouse.y);
  frame.command.forward =
      static_cast<float>(input.IsKeyDown(keys[GameKeyBindings::Forward])) -
      static_cast<float>(input.IsKeyDown(keys[GameKeyBindings::Back]));
  frame.command.right =
      static_cast<float>(input.IsKeyDown(keys[GameKeyBindings::Right])) -
      static_cast<float>(input.IsKeyDown(keys[GameKeyBindings::Left]));
  frame.command.run = input.IsKeyDown(keys[GameKeyBindings::Sprint]);
  frame.leftDown = input.IsKeyDown(keys[GameKeyBindings::LeftFoot]);
  frame.rightDown = input.IsKeyDown(keys.RightFoot(solo));
  frame.command.interactHeld = input.IsKeyDown(useKey);
  return frame;
}
