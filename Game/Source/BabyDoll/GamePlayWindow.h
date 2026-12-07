#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <imgui.h>

// Game-side borderless display policy. The engine keeps handling WM_SIZE and
// the renderer keeps its normal swapchain resize path. No display-mode change.
class GamePlayWindow {
public:
  bool Enter() {
    if (active)
      return true;
    if (!ImGui::GetCurrentContext())
      return false;
    auto *vp = ImGui::GetMainViewport();
    HWND candidate = static_cast<HWND>(
        vp->PlatformHandleRaw ? vp->PlatformHandleRaw : vp->PlatformHandle);
    if (!IsWindow(candidate))
      return false;
    DWORD process = 0;
    GetWindowThreadProcessId(candidate, &process);
    if (process != GetCurrentProcessId())
      return false;
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromWindow(candidate, MONITOR_DEFAULTTONEAREST),
                         &monitor))
      return false;
    placement = {sizeof(placement)};
    if (!GetWindowPlacement(candidate, &placement))
      return false;
    window = candidate;
    style = GetWindowLongPtrW(window, GWL_STYLE);
    exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    SetWindowLongPtrW(window, GWL_STYLE,
                      (style & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
    SetWindowLongPtrW(window, GWL_EXSTYLE,
                      exStyle & ~(WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE));
    const auto &r = monitor.rcMonitor;
    if (!SetWindowPos(window, HWND_TOP, r.left, r.top, r.right - r.left,
                      r.bottom - r.top, SWP_FRAMECHANGED | SWP_NOACTIVATE)) {
      RestoreWindow();
      return false;
    }
    active = true;
    return true;
  }
  void Restore() {
    if (!active)
      return;
    RestoreWindow();
    active = false;
  }
  bool IsFullscreen() const { return active; }
  bool CoversMonitor() const {
    if (!active || !IsWindow(window))
      return false;
    RECT r;
    MONITORINFO m{sizeof(m)};
    return GetWindowRect(window, &r) &&
           GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST),
                           &m) &&
           EqualRect(&r, &m.rcMonitor);
  }
  void Toggle() {
    if (active)
      Restore();
    else
      Enter();
  }

private:
  void RestoreWindow() {
    if (!IsWindow(window))
      return;
    SetWindowLongPtrW(window, GWL_STYLE, style);
    SetWindowLongPtrW(window, GWL_EXSTYLE, exStyle);
    SetWindowPlacement(window, &placement);
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                     SWP_FRAMECHANGED);
  }
  HWND window = nullptr;
  WINDOWPLACEMENT placement{};
  LONG_PTR style = 0, exStyle = 0;
  bool active = false;
};
