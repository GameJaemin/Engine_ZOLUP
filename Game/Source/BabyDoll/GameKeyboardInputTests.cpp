#include "GameKeyboardInputTests.h"
#include "GameKeyboardInput.h"
#include "PrototypeInputAdapter.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <algorithm>

void RunGameKeyboardInputTests(
    const std::function<void(bool, const char *)> &check) {
  PrototypeInputAdapter adapter;
  GameKeyboardState keyboard;
  InputState ime; // IME consumed the legacy letter event (VK_PROCESSKEY).
  keyboard.Record(0x1f, false, false); // S
  auto first = keyboard.Read(ime);
  check(adapter.Read(first, true).command.feet == std::vector<int>{0},
        "physical S reaches solo foot controls even without a legacy letter "
        "event");
  keyboard.Record(0xf2, false, false); // Hangul toggle is not a game key.
  keyboard.Record(0x1f, false, false); // OS repeat while IME mode changes.
  ime.PressKey(
      Key::S); // Legacy delivery may resume after switching to English.
  auto held = keyboard.Read(ime);
  check(held.IsKeyDown(Key::S) && adapter.Read(held, true).command.feet.empty(),
        "Hangul toggle and duplicate legacy delivery do not repeat a held foot "
        "press");
  keyboard.Record(0x1f, false, true);
  keyboard.Record(0x1f, false, false);
  check(adapter.Read(keyboard.Read({}), true).command.feet ==
            std::vector<int>{0},
        "release and repress across an IME switch produces exactly one new "
        "foot step");
  keyboard.ReleaseAll();
  keyboard.Read({});
  keyboard.Record(0x11, false, false); // W
  keyboard.Record(0x20, false, false); // D
  keyboard.Record(0x2a, false, false); // left Shift
  auto wasd = adapter.Read(keyboard.Read({}), true, true);
  check(wasd.command.forward == 1 && wasd.command.right == 1 &&
            wasd.command.run,
        "physical WASD and sprint work independently of the IME");
  keyboard.Record(0x14, false, false); // T
  auto use = adapter.Read(keyboard.Read({}));
  check(use.command.interact && use.command.interactHeld,
        "physical T supplies both interaction press and hold through the IME");
  keyboard.Record(0x14, false, true);
  check(!adapter.Read(keyboard.Read({})).command.interactHeld,
        "physical interaction release clears the held action");
  keyboard.Record(0x36, false, false); // right Shift
  keyboard.Record(0x2a, false, true);
  check(keyboard.Read({}).IsKeyDown(Key::Shift),
        "releasing one Shift keeps the other Shift held");
  keyboard.ReleaseAll();
  auto unfocused = keyboard.Read({});
  check(!unfocused.IsKeyDown(Key::W) && !unfocused.IsKeyDown(Key::D) &&
            !unfocused.IsKeyDown(Key::Shift),
        "focus loss releases all physical game keys");
  // Verify every engine keyboard binding, including menu, puzzle and number
  // keys.
  const unsigned short scans[] = {
      0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,
      0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d,
      0x15, 0x2c, 0x0b, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a,
      0x39, 0x1c, 0x01, 0x0f, 0x2a, 0x1d, 0x38, 0x48, 0x50, 0x4b, 0x4d, 0x34};
  bool allKeys = true;
  for (unsigned i = 0; i < std::size(scans); ++i) {
    const Key expected = i < 47 ? static_cast<Key>(i + 1) : Key::Period;
    const bool extended = expected >= Key::Up && expected <= Key::Right;
    keyboard.Record(scans[i], extended, false);
    auto frame = keyboard.Read({});
    allKeys &= frame.IsKeyDown(expected) && frame.GetFrameEvents().size() == 1;
    keyboard.Record(scans[i], extended, true);
    allKeys &= !keyboard.Read({}).IsKeyDown(expected);
  }
  check(allKeys, "all letter, number, menu, modifier and arrow bindings "
                 "resolve from scan codes");
  InputState mouse;
  mouse.PressKey(Key::MouseRight);
  mouse.RecordMousePosition(123, 456);
  mouse.AddRawMouseDelta(7, -9);
  mouse.AddMouseWheelDelta(2);
  auto combined = keyboard.Read(mouse);
  auto soloUse = adapter.Read(combined, true);
  check(soloUse.command.interact && soloUse.command.interactHeld &&
            combined.GetMousePosition()->x == 123 &&
            soloUse.command.mouseX == 7 && soloUse.command.mouseY == -9 &&
            combined.GetMouseWheelDelta() == 2,
        "raw keyboard preserves mouse interaction, position, relative motion "
        "and wheel");
  mouse.ClearFrameEvents();
  check(!adapter.Read(keyboard.Read(mouse), true).command.interact,
        "held mouse interaction does not gain repeated presses when merging "
        "keyboard input");
  // Register on a hidden native window and ensure previous keyboard ownership
  // is restored.
  const auto registered = [] {
    UINT count = 0;
    GetRegisteredRawInputDevices(nullptr, &count, sizeof(RAWINPUTDEVICE));
    std::vector<RAWINPUTDEVICE> devices(count);
    if (count)
      GetRegisteredRawInputDevices(devices.data(), &count,
                                   sizeof(RAWINPUTDEVICE));
    RAWINPUTDEVICE result{1, 6, RIDEV_REMOVE, nullptr};
    for (auto d : devices)
      if (d.usUsagePage == 1 && d.usUsage == 6)
        result = d;
    return result;
  };
  const auto before = registered();
  HWND window =
      CreateWindowExW(0, L"STATIC", L"Game keyboard test", WS_POPUP, 0, 0, 1, 1,
                      nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
  {
    GameKeyboardInput native;
    check(window && native.Attach(window),
          "game window installs foreground raw keyboard collection");
    const auto device = registered();
    check(device.hwndTarget == window && device.dwFlags == 0,
          "raw keyboard leaves legacy text and IME composition enabled");
  }
  const auto after = registered();
  check(before.hwndTarget == after.hwndTarget &&
            before.dwFlags == after.dwFlags,
        "ending game input restores the previous raw keyboard registration");
  if (window)
    DestroyWindow(window);
}
