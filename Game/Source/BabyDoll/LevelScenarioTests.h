#pragma once
#include "LevelScenario.h"
#include "ScenarioOverlapTriggers.h"
#include "InteractionAssist.h"
#include "LevelScenarioInteraction.h"
#include "BeltPath.h"
#include "PrototypeMapTests.h"
#include "ContentAuthoring.h"
#include <fstream>
#include <set>

struct LevelScenarioTests final : IApplication {
  std::function<void(World &)> beforePlay;
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  EditorVisibility visibility;
  std::unique_ptr<EditorWorldSession> editor;
  TextureRenderTarget2D target;
  bool done = false;
  bool floorsOnly = false;
  void CheckFloors(BabyDollApplication& app);
  int captureFrame = 0;
  bool imageWritten = false;
  bool UsesGui() const noexcept override { return true; }
  static void Check(bool ok, const char *label);
  static int Rules();
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override {
    if (PrototypeMap::active)
      PrototypeMap::active->Advance();
  }
  void OnShutdown() noexcept override;
};
