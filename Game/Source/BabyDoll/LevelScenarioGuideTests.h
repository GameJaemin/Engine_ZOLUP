#pragma once
#include "DataHub_Interface.h"
#include "LevelScenarioPresentation.h"
#include "LevelScenarioTests.h"
#include "PlayGuideLabels.h"

// Native Play clone + real ImGui widgets/draw lists. Does not simulate OS
// focus.
struct LevelScenarioGuideTests final : IApplication {
  LevelScenarioTests fixture;
  int frame = 0;
  float fullWidth = 0;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  static void Dump(const char *name,
                   std::initializer_list<ImDrawList *> lists);
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
