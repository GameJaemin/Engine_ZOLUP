#pragma once
#include "HidingAuthoring.h"
#include "TriggerAuthoringTests.h"

struct HidingAuthoringTests final : IApplication {
  Engine *engine = nullptr;
  WorldContext *edit = nullptr, *play = nullptr;
  EditorSelection selection;
  EditorUndoRedo undoRedo;
  std::unique_ptr<EditorWorldSession> session;
  InspectorPanel inspector;
  TextureRenderTarget2D target;
  int frame = 0;
  bool starting = false, finished = false;
  Vector3 savedEntry, savedHide, savedExit;
  static void Check(bool ok, const char *text) {
    LevelScenarioTests::Check(ok, text);
  }
  static GameObject *Find(World &w);
  static const FieldInfo<Component> &Field(const Component &c, const char *name);
  struct View final : Viewport {
    EditorSelection *selection = nullptr;
    bool BuildSceneView(SceneView &v) override;
  };
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override;
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override;
};
