#pragma once
#include "IApplication.h"
#include <memory>
class Engine;
struct BabyDollOnlineLaunch;

// Player launch: load the authored map and show its title, without the editor.
class GameStartApplication final : public IApplication {
public:
  explicit GameStartApplication(const BabyDollOnlineLaunch &launch,
                                bool test = false);
  ~GameStartApplication() override;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &engine) override;
  void OnUpdate(const InputState &input, float dt) override;
  void OnGui() override;
  void OnShutdown() noexcept override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
};
