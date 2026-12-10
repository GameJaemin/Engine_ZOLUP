#pragma once
#include "LevelScenarioGuideTests.h"
#include "Panels/InspectorPanel.h"
#include "SelectionHighlight.h"
#include "TriggerAuthoring.h"
#include <fstream>

struct TriggerAuthoringTests final : IApplication {
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> session;
  InspectorPanel inspector;
  TextureRenderTarget2D target;
  ObjectID selected;
  int frame = 0;
  bool starting = false, finished = false;
  struct View final : Viewport {
    EditorSelection *selection = nullptr;
    bool BuildSceneView(SceneView &v) override;
  };
  static void Check(bool value, const char *text) {
    LevelScenarioTests::Check(value, text);
  }
  static PrototypeTriggerVolumeComponent *Find(World &w, const char *id);
  static const FieldInfo<Component> &Field(const char *name);
  static void CheckRuntimeOverlaps(BabyDollApplication &a);
  static void CheckSensorGeometry(World &world);
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override;
};
