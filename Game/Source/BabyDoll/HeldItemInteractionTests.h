#pragma once
#include "IApplication.h"
#include <memory>
class BabyDollApplication;
struct HeldItemInteractionTests final : IApplication {
  HeldItemInteractionTests();
  ~HeldItemInteractionTests() override;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &engine) override;
  void OnUpdate(const InputState &, float) override;
  void OnShutdown() noexcept override;
private:
  void CheckItems(BabyDollApplication &app);
  struct Impl;
  std::unique_ptr<Impl> impl;
};
