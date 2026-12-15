#pragma once
#include "Core/Math/Vector3.h"
#include <array>
#include <cstdint>
#include <vector>

class GameObject;
class StitchBrainComponent;
class PoseAnimatorComponent;
class StitchVisualComponent;
class GameplaySpace;

// References to placed actors. The application owns neither actor nor
// component.
struct ScenarioStitchActors {
  struct Actor {
    GameObject *root = nullptr, *model = nullptr, *effectRoot = nullptr;
    StitchBrainComponent *brain = nullptr;
    PoseAnimatorComponent *animator = nullptr;
    StitchVisualComponent *effect = nullptr;
    Vector3 start;
    std::vector<Vector3> authoredRoute, appliedRoute;
    std::uint64_t topology = 0;
    bool filtered = false;
    // No placed point was reachable at the last check: the placed route is
    // kept and checked again from fallbackFrom / after fallbackTime.
    bool fallback = false;
    Vector3 fallbackFrom;
    float fallbackTime = 0.0f;
  };
  std::array<Actor, 2> actors;
  int active = 0;
};

// Excludes disconnected points, using a space where only forbidden doors block.
std::vector<Vector3> ReachableScenarioPatrol(const GameplaySpace &space,
                                             const Vector3 &start,
                                             const std::vector<Vector3> &points,
                                             float radius);
