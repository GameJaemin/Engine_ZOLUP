#pragma once
#include "Viewport.h"
#include <memory>
// Game composition: mirrors render component references, owns no content
// actors. The UI World is never ticked; the stock editor still owns Play
// simulation.
class PrototypeMapViewport final : public Viewport {
public:
  PrototypeMapViewport();
  ~PrototypeMapViewport() override;
  void ClearCaptures();
  void PreparePresentation();
  void SetDirectWindowOutput(bool value) { directWindowOutput=value; }
  bool BuildSceneView(SceneView &view) override;
  bool BuildGameInput(const InputState &, InputState &) override {
    return false;
  }

private:
  struct Impl;
  std::unique_ptr<Impl> impl;
  bool directWindowOutput = false;
};
