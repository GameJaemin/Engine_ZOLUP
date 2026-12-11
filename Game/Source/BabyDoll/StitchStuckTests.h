#pragma once
#include "LevelScenarioTests.h"

// --stitch-stuck-test: on the real 1F map, Stitch runs his own AI for a long
// while around every hiding table (doll hidden in a fresh and in a spent
// table, doll standing beside it, doll far away while he patrols). It fails
// when he roars again and again in one place, or stands still while he
// should be walking (stuck on something), and prints where.
struct StitchStuckTests final : IApplication {
  LevelScenarioTests fixture;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override { fixture.OnGui(); }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }

private:
  bool ran = false;
};
