#include "GameKeyboardInput.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <CommCtrl.h>
#include <vector>
#pragma comment(lib, "Comctl32.lib")

namespace {
Key ScanKey(unsigned short scan, bool extended) {
  if (extended) {
    switch (scan) {
    case 0x1c:
      return Key::Enter;
    case 0x1d:
      return Key::Control;
    case 0x38:
      return Key::Alt;
    case 0x48:
      return Key::Up;
    case 0x50:
      return Key::Down;
    case 0x4b:
      return Key::Left;
    case 0x4d:
      return Key::Right;
    default:
      return Key::Unknown;
    }
  }
  constexpr Key letters[] = {Key::Q, Key::W, Key::E, Key::R, Key::T,
                             Key::Y, Key::U, Key::I, Key::O, Key::P};
  constexpr Key home[] = {Key::A, Key::S, Key::D, Key::F, Key::G,
                          Key::H, Key::J, Key::K, Key::L};
  constexpr Key bottom[] = {Key::Z, Key::X, Key::C, Key::V,
                            Key::B, Key::N, Key::M};
  if (scan >= 0x10 && scan <= 0x19)
    return letters[scan - 0x10];
  if (scan >= 0x1e && scan <= 0x26)
    return home[scan - 0x1e];
  if (scan >= 0x2c && scan <= 0x32)
    return bottom[scan - 0x2c];
  if (scan >= 0x02 && scan <= 0x0a)
    return static_cast<Key>(static_cast<int>(Key::Number1) + scan - 0x02);
  switch (scan) {
  case 0x0b:
    return Key::Number0;
  case 0x01:
    return Key::Escape;
  case 0x0f:
    return Key::Tab;
  case 0x1c:
    return Key::Enter;
  case 0x1d:
    return Key::Control;
  case 0x2a:
  case 0x36:
    return Key::Shift;
  case 0x34:
    return Key::Period;
  case 0x38:
    return Key::Alt;
  case 0x39:
    return Key::Space;
  default:
    return Key::Unknown;
  }
}
constexpr Key MouseKeys[] = {Key::MouseLeft, Key::MouseRight, Key::MouseMiddle};
bool IsMouse(Key key) {
  return key == Key::MouseLeft || key == Key::MouseRight ||
         key == Key::MouseMiddle;
}
} // namespace

void GameKeyboardState::Record(unsigned short scan, bool extended,
                               bool released) {
  if (scan >= 256)
    return;
  const auto key = ScanKey(scan, extended);
  if (key == Key::Unknown)
    return; // Includes Hangul/Hanja and IME mode switches.
  const auto index = scan + (extended ? 256 : 0);
  if (down[index] == !released)
    return;
  down[index] = !released;
  if (!released) {
    state.PressKey(key);
    return;
  }
  // Both Shift/Control/Alt keys share a game binding. Releasing one must not
  // release the other physical key while it is still held.
  for (unsigned short i = 0; i < down.size(); ++i)
    if (down[i] && ScanKey(i % 256, i >= 256) == key)
      return;
  state.ReleaseKey(key);
}
void GameKeyboardState::ReleaseAll() {
  down.fill(false);
  state.ReleaseAllKeys();
}
InputState GameKeyboardState::Read(const InputState &mouse) {
  // Keep engine mouse capture, position, wheel and raw relative motion intact.
  for (const auto &event : mouse.GetFrameEvents()) {
    if (!IsMouse(event.key))
      continue;
    if (event.type == KeyEventType::Pressed)
      state.PressKey(event.key);
    else
      state.ReleaseKey(event.key);
  }
  for (auto key : MouseKeys) {
    if (mouse.IsKeyDown(key))
      state.PressKey(key);
    else
      state.ReleaseKey(key);
  }
  state.ResetMouseInput();
  if (auto p = mouse.GetMousePosition())
    state.RecordMousePosition(p->x, p->y);
  const auto delta = mouse.GetRawMouseDelta();
  state.AddRawMouseDelta(delta.x, delta.y);
  state.AddMouseWheelDelta(mouse.GetMouseWheelDelta());
  auto result = state;
  state.ClearFrameEvents();
  return result;
}

struct GameKeyboardInput::Impl {
  HWND window = nullptr;
  GameKeyboardState keys;
  RAWINPUTDEVICE previous{0x01, 0x06, RIDEV_REMOVE, nullptr};
  static LRESULT CALLBACK Procedure(HWND hwnd, UINT message, WPARAM wParam,
                                    LPARAM lParam, UINT_PTR, DWORD_PTR data) {
    auto &self = *reinterpret_cast<Impl *>(data);
    if (message == WM_KILLFOCUS)
      self.keys.ReleaseAll();
    if (message == WM_INPUT && GetFocus() == hwnd) {
      RAWINPUT input{};
      UINT size = sizeof(input);
      if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
                          &input, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
          input.header.dwType == RIM_TYPEKEYBOARD &&
          input.data.keyboard.VKey != 255) {
        const auto &k = input.data.keyboard;
        if (!(k.Flags & RI_KEY_E1) && k.VKey != VK_HANGUL && k.VKey != VK_HANJA)
          self.keys.Record(k.MakeCode, (k.Flags & RI_KEY_E0) != 0,
                           (k.Flags & RI_KEY_BREAK) != 0);
      }
    }
    // Preserve normal text/IME and engine/ImGui messages, including WM_INPUT
    // cleanup.
    return DefSubclassProc(hwnd, message, wParam, lParam);
  }
  void Detach() {
    if (!window)
      return;
    RegisterRawInputDevices(&previous, 1, sizeof(previous));
    if (IsWindow(window))
      RemoveWindowSubclass(window, Procedure, reinterpret_cast<UINT_PTR>(this));
    window = nullptr;
    keys.ReleaseAll();
  }
  ~Impl() { Detach(); }
};
GameKeyboardInput::GameKeyboardInput() : impl(std::make_unique<Impl>()) {}
GameKeyboardInput::~GameKeyboardInput() = default;
bool GameKeyboardInput::Attach(void *handle) {
  auto window = static_cast<HWND>(handle);
  auto &s = *impl;
  if (s.window == window && IsWindow(window))
    return true;
  s.Detach();
  if (!IsWindow(window) ||
      GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId())
    return false;
  UINT count = 0;
  if (GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE)) ==
      UINT(-1))
    return false;
  std::vector<RAWINPUTDEVICE> devices(count);
  if (count && GetRegisteredRawInputDevices(devices.data(), &count,
                                            sizeof(RAWINPUTDEVICE)) == UINT(-1))
    return false;
  s.previous = {0x01, 0x06, RIDEV_REMOVE, nullptr};
  for (const auto &device : devices)
    if (device.usUsagePage == 0x01 && device.usUsage == 0x06)
      s.previous = device;
  if (!SetWindowSubclass(window, Impl::Procedure,
                         reinterpret_cast<UINT_PTR>(&s),
                         reinterpret_cast<DWORD_PTR>(&s)))
    return false;
  // Foreground only, without NOLEGACY: text fields still receive normal IME
  // input.
  RAWINPUTDEVICE keyboard{0x01, 0x06, 0, window};
  if (!RegisterRawInputDevices(&keyboard, 1, sizeof(keyboard))) {
    RemoveWindowSubclass(window, Impl::Procedure,
                         reinterpret_cast<UINT_PTR>(&s));
    return false;
  }
  s.window = window;
  return true;
}
InputState GameKeyboardInput::Read(const InputState &legacy) {
  return impl->window ? impl->keys.Read(legacy) : legacy;
}
