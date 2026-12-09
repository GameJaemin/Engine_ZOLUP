#pragma once
#include "Core/Math/Vector3.h"
#include <optional>
#include <span>
class GameplaySpace;
// Find a supported standing point reachable in the low exit posture, without
// crossing new walls or jumping to another floor.
std::optional<Vector3>
SafeTableExitLanding(const GameplaySpace &space, const Vector3 &current,
                     std::span<const Vector3> alternatives, float radius,
                     float height);
