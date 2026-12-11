#pragma once
#include "HudRoot.h"
#include <array>
#include <string>
class CameraComponent;
class GameplaySpace;
class PoseAnimatorComponent;
struct BodyHeartVisualTests;
namespace BabyDoll {
// Optional presentation only: never changes heart rate, hearing or AI.
class BodyHeartVisual {
  friend struct ::BodyHeartVisualTests;
public:
  explicit BodyHeartVisual(HudRoot &root);
  void Step(float bpm, float simulationTime);
  void Draw(HudRoot &root, CameraComponent &camera,
            const PoseAnimatorComponent *animator, Vector3 fallback,
            const GameplaySpace &space);
private:
  static constexpr int Columns = 48;
  struct Slice { float top = 0, bottom = 0; };
  std::array<Slice, Columns> shape;
  std::array<HudRoot::Image, Columns * 6> images;
  bool enabled = false;
  std::string anchor = "spine_03";
  float widthCm = 16, offsetY = 0, opacity = .85f, pulseScale = .22f;
  float phase = 0, previousTime = -1, previousBpm = 72;
};
}
