#pragma once
#include "IApplication.h"
#include <memory>
class Engine;
struct BabyDollOnlineLaunch;

// Player launch: load the authored map and show its title, without the editor.
class GameStartApplication final : public IApplication {
public:
  explicit GameStartApplication(const BabyDollOnlineLaunch &launch);
  ~GameStartApplication() override;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &engine) override;
  // Floor changes are opened by the Engine (World::OpenLevel); nothing to do here.
  void OnUpdate(const InputState &, float) override {}
  void OnGui() override;
  void OnShutdown() noexcept override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
