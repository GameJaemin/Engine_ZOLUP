#pragma once
#include "InteractionAssist.h"
#include "LevelScenarioInteraction.h"
#include "LevelScenarioPresentation.h"
#include "PlayGuideLabels.h"

// Replaceable ImGui presentation. No quest flags, rewards, teleports or saves.
namespace ScenarioGuide {
inline constexpr wchar_t AtlasName[] = L"BabyDoll.Readable.PlayGuide";
inline float Scale(int row, float width) {
  return (std::min)(.65f, width / PlayGuideText::Widths[row]);
}
inline float Height(int row, float width) { return 64 * Scale(row, width); }
void Label(ImDrawList *d, int row, ImVec2 p, float width);
// Crop title/body separately so a long sentence cannot shrink the heading.
void Band(ImDrawList *d, int row, ImVec2 p, float width, bool title,
                 float cap = .8f);
int Objective(const LevelScenario &s);
int NextAction(const LevelScenario &s,
                      const ScenarioPresentation::Goal &g, Vector3 player);
int Requirement(ScenarioInteraction::Status status);
Vector3 RouteTarget(const ContentItem &item, Vector3 player);
const std::vector<Vector3> &
Route(const void *owner, const LevelScenario &s, const GameplaySpace &space,
      Vector3 player, const ContentItem &item, const PrototypeConfig &config);
void Row(int row);
void Step(int row);
void ShortLabel(ImDrawList *d, int row, ImVec2 p, float width);
int RoomLabel(const std::string &name);
bool Button(int row, bool selected = false, float requestedWidth = 0,
                   bool compact = false);
int UseGuide(const std::string &role);
std::pair<Vector3, Vector3> VisualBounds(const ContentItem &i);
ImVec2 WirePoint(ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d, float t);
bool HitWire(ImVec2 point, ImVec2 a, ImVec2 b, ImVec2 c, ImVec2 d,
                    float radius);
int Hint(const ScenarioPresentation::Goal &g);
std::array<bool, 6> Milestones(const LevelScenario &s);
void Progress(ImDrawList *d, ImVec2 p, float width,
                     const LevelScenario &s);
} // namespace ScenarioGuide
