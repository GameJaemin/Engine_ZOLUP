#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"
#include <string>

// Placed level change (Kit/Level Transition prefab). The same object carries an
// engine BoxColliderComponent sensor (WorldDynamic, Overlap with Pawn): when the
// player's trigger probe overlaps it in Play, the screen fades out, the host
// loads targetLevel and the player arrives at arrivalID (a marker or start
// designID in that map; empty: the map's own start), then fades back in.
class LevelTransitionComponent final : public Component {
public:
  std::string targetLevel; // project path, e.g. Game/Content/Maps/L_B1F_Factory.level.json
  std::string arrivalID;
  float fadeSeconds = 1;
  void BeginPlay() override;
  // True when targetLevel names an existing .level.json file.
  bool TargetExists() const;
  static bool Register(TypeRegistry<Component> &registry);
};
