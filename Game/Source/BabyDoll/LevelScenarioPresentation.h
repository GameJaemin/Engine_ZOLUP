#pragma once
#include "LevelScenario.h"
namespace ScenarioPresentation {
struct Goal { std::string id; int caption=0,icon=0; };
Goal FirstFloorGoal(const LevelScenario& s,bool inPassage,bool hasItem,bool doorOpen,bool creatureInside);
}
