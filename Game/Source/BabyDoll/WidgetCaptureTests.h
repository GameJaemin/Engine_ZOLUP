#pragma once
#include "IApplication.h"
#include <memory>
struct WidgetCaptureTests final : IApplication {
  WidgetCaptureTests();
  ~WidgetCaptureTests() override;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
