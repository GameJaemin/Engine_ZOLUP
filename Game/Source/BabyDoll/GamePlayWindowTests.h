#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Engine.h"
#include <Windows.h>
#include <imgui.h>
#include <cstdio>
#include <stdexcept>

// Checks the engine's borderless fullscreen (Engine::SetWindowMode) that the game uses for F11.
struct GamePlayWindowTests final : IApplication {
  Engine *engine = nullptr;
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
      Check(engine->SetWindowMode(WindowMode::WindowedFullscreen),
            "borderless fullscreen starts through Engine::SetWindowMode");
    }
    if (frame == 3) {
      RECT covered;
      MONITORINFO monitor{sizeof(monitor)};
      Check(engine->GetWindowMode() == WindowMode::WindowedFullscreen &&
                GetWindowRect(window, &covered) &&
                GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
                                &monitor) &&
                EqualRect(&covered, &monitor.rcMonitor),
            "native game window covers the entire selected monitor");
      Check(!(GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION),
            "fullscreen removes the window title bar");
      Check(engine->SetWindowMode(WindowMode::Windowed),
            "windowed mode is requested through Engine::SetWindowMode");
    }
    if (frame == 6) {
      RECT restored;
      GetWindowRect(window, &restored);
      Check(engine->GetWindowMode() == WindowMode::Windowed &&
                GetWindowLongPtrW(window, GWL_STYLE) == style,
            "windowed toggle restores original native style");
      Check(EqualRect(&restored, &original),
            "windowed toggle restores original placement and size");
      engine->RequestExit();
    }
  }
  void OnShutdown() noexcept override {}
};
