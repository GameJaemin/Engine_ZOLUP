#pragma once
#include "Core/Math/Vector2.h"
#include "InteractionAssist.h"
#include "LevelScenarioInteraction.h"
#include "LevelScenarioPresentation.h"
#include "ScenarioGuideKeys.h"

// Optional developer goal queries and route helpers. No player UI drawing.
namespace ScenarioGuide {
int Objective(const LevelScenario &s);
int NextAction(const LevelScenario &s,
                      const ScenarioPresentation::Goal &g, Vector3 player);
int Requirement(ScenarioInteraction::Status status);
Vector3 RouteTarget(const ContentItem &item, Vector3 player);
const std::vector<Vector3> &
Route(const void *owner, const LevelScenario &s, const GameplaySpace &space,
      Vector3 player, const ContentItem &item, const PrototypeConfig &config);



int RoomLabel(const std::string &name);

int UseGuide(const std::string &role);
std::pair<Vector3, Vector3> VisualBounds(const ContentItem &i);
Vector2 WirePoint(Vector2 a, Vector2 b, Vector2 c, Vector2 d, float t);
bool HitWire(Vector2 point, Vector2 a, Vector2 b, Vector2 c, Vector2 d,
                    float radius);
int Hint(const ScenarioPresentation::Goal &g);
std::array<bool, 6> Milestones(const LevelScenario &s);

} // namespace ScenarioGuide
