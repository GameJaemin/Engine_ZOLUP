#include "GameRig.h"
#include "LayerNavigation.h"
#include "LevelScenarioTests.h"
#include "ScenarioStitchActors.h"

void LevelScenarioTests::CheckFloors(BabyDollApplication &a) {
  auto &s = *a.levelScenario;
  auto *first = a.brain;
  const auto count = a.world->GetGameObjects().size();
  s.runs.clear();
  s.cut = 0;
  s.moving = false;
  s.scriptMonster = false;
  s.runs.push_back({"floor.test", {"chapter|2"}});
  a.paused = false;
  PrototypeCommand command;
  a.StepScenario(command, 1.f / 120);
  Check(s.chapter == 2 && a.brain != first &&
            a.monsterObject == GameRig::Find(*a.world, "stitchBasement"),
        "floor change selects the preplaced basement actor");
  auto *barrier = a.ScenarioBinding("stairs.shutter");
  Check(barrier != nullptr, "stair fire shutter binding exists");
  std::printf("  stair shutter closed=%d door=%d passable=%d obstacle=%zu/%zu "
              "enabled=%d role=%s\n",
              s.shutters["stairs.shutter"].closed,
              int(barrier->door != nullptr),
              barrier->door ? int(barrier->door->IsPassable()) : -1,
              barrier->obstacle, a.space.obstacles.size(),
              barrier->obstacle < a.space.obstacles.size()
                  ? int(a.space.obstacles[barrier->obstacle].enabled)
                  : -1,
              barrier->item.role.c_str());
  Check(s.shutters["stairs.shutter"].closed && barrier->door &&
            !barrier->door->IsPassable() &&
            barrier->obstacle < a.space.obstacles.size() &&
            a.space.obstacles[barrier->obstacle].enabled,
        "stair fire shutter closes and blocks return");
  const auto route = a.brain->GetPatrolRoute(a.brain->GetPosition().y);
  const auto start = a.brain->GetPosition();
  std::printf("  basement start %.0f %.0f %.0f, reachable patrol points %zu\n",
              start.x, start.y, start.z, route.size());
  Check(route.size() >= 2,
        "basement starts outside the locked room with connected patrol points");
  for (auto p : route)
    std::printf("  patrol %.0f %.0f %.0f\n", p.x, p.y, p.z);
  StitchBrainComponent walker;
  walker.Reset(start);
  walker.SetPatrolRoute(route, 0.f);
  StitchObservation silent;
  silent.playerPosition = {0, 0, 0};
  silent.playerFloor = a.config.FloorAt(0);
  silent.catchBlocked = true;
  float walked = 0;
  Vector3 previous = start;
  for (int n = 0; n < 3600; ++n) {
    walker.Step(silent, 1.f / 120, a.config, a.space);
    walked += (walker.GetPosition() - previous).Length();
    previous = walker.GetPosition();
  }
  std::printf("  basement patrol walked %.0f cm\n", walked);
  Check(walked > 200 && std::abs(walker.GetPosition().y - start.y) < 1,
        "basement Stitch actually patrols his own floor with the player "
        "upstairs");
  Check(a.world->GetGameObjects().size() == count,
        "floor transition spawns no actors");
  const auto left = first->GetPosition();
  a.Simulate({}, 1.f / 120);
  Check((first->GetPosition() - left).Length() < .001f && left.y > -100,
        "first-floor Stitch stays inactive on his own floor");
  a.SaveCheckpoint(false);
  a.RestoreCheckpoint();
  Check(a.monsterObject == GameRig::Find(*a.world, "stitchBasement") &&
            s.shutters["stairs.shutter"].closed,
        "checkpoint preserves the basement actor and closed return shutter");
  a.ResetRun(false);
  Check(a.monsterObject == GameRig::Find(*a.world, "stitch") && a.levelScenario->chapter == 1,
        "new run returns to first-floor actor");
}
