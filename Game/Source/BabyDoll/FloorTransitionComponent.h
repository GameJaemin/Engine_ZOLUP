#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"
#include <string>

// Placed floor change inside one map (Kit/Floor Transition prefab, Level_Main).
// Like LevelTransitionComponent, the same object carries an engine
// BoxColliderComponent sensor (WorldDynamic, Overlap with Pawn): when the
// player's trigger probe overlaps it in Play, the screen fades out, the story
// moves to chapter and the player arrives at arrivalID (a marker or start
// designID on that floor; empty: the chapter's start), then fades back in.
// No map is loaded.
class FloorTransitionComponent final : public Component {
public:
  std::string arrivalID = "b1.start";
  int chapter = 2;
  float fadeSeconds = 1;
  void BeginPlay() override;
  static bool Register(TypeRegistry<Component> &registry);
};
