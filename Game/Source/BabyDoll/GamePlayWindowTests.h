#pragma once
#include "Engine.h"
#include "GamePlayWindow.h"
#include <cstdio>
#include <stdexcept>

struct GamePlayWindowTests final : IApplication {
  Engine *engine = nullptr;
  GamePlayWindow display;
  HWND window = nullptr;
  LONG_PTR style = 0;
  RECT original{};
  int frame = 0;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override {
    engine = &e;
    return true;
  }
  void OnUpdate(const InputState &,float) override {}
  static void Check(bool ok, const char *text) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text);
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(text);
  }
  void OnGui() override {
    ++frame;
    if (frame == 1) {
      auto *vp = ImGui::GetMainViewport();
      window = static_cast<HWND>(vp->PlatformHandleRaw ? vp->PlatformHandleRaw
                                                       : vp->PlatformHandle);
      Check(IsWindow(window),
            "game display resolves only its native process window");
      style = GetWindowLongPtrW(window, GWL_STYLE);
      GetWindowRect(window, &original);
      Check(display.Enter(),
            "borderless fullscreen starts through game-owned policy");
    }
    if (frame == 3) {
      Check(display.CoversMonitor(),
            "native game window covers the entire selected monitor");
      Check(!(GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION),
            "fullscreen removes the window title bar");
      display.Toggle();
    }
    if (frame == 6) {
      RECT restored;
      GetWindowRect(window, &restored);
      Check(!display.IsFullscreen() &&
                GetWindowLongPtrW(window, GWL_STYLE) == style,
            "windowed toggle restores original native style");
      Check(EqualRect(&restored, &original),
            "windowed toggle restores original placement and size");
      engine->RequestExit();
    }
  }
  void OnShutdown() noexcept override { display.Restore(); }
};
