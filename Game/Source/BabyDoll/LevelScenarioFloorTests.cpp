#include "GameRig.h"
#include "LayerNavigation.h"
#include "LevelScenarioTests.h"
#include "PatrolRouteAuthoring.h"
#include "ScenarioStitchActors.h"

void LevelScenarioTests::CheckFloors(BabyDollApplication &a) {
  auto &s = *a.levelScenario;
  auto *first = a.brain;
  const auto count = a.world->GetGameObjects().size();
  for (float height : {-1100.f,-900.f,-700.f,-500.f})
    for (float z : {-650.f,-300.f,100.f,500.f}) {
      const Vector3 from{-810,height,z};
      const float distance=a.space.CameraDistance(from,{-1,0,0},350,18);
      Check(distance<90,"conveyor left shaft wall blocks the camera throughout the slope height");
    }
  Check(!GameRig::Find(*a.world,"stitchBasement")->IsActiveInHierarchy(),
        "placed basement actor is inactive before the descent");
  Check(a.config.cameraDistance == 430 &&
            a.config.runningCameraDistance == 560 &&
            a.config.cameraShoulder == 35 && a.config.cameraAimHeight == 195 &&
            a.config.cameraVerticalOffset == 10 && a.config.cameraFov == 80 &&
            a.config.runningCameraFov == 96 && a.config.cameraFollow == 16 &&
            a.config.cameraMaxLag == 60 && a.config.maxSpeed == 680 &&
            a.config.hideExitTime == 1,
        "placed Player camera and GameRules apply the v5 camera, maximum speed "
        "and hiding exit values");
  GameplaySpace allowed = a.space;
  for (const auto &b : a.contentScene->gameplay)
    if (b.door && b.obstacle < allowed.obstacles.size() &&
        !b.item.monsterCannotOpen && b.door->MonsterCanBreak())
      allowed.obstacles[b.obstacle].enabled = false;
  int narrower = 0;
  for (const char *id : {"1f.hall", "1f.exhibit", "1f.loop", "b1.patrol"})
    if (auto authored = PatrolRouteAuthoring::Find(*a.world, id))
      for (std::size_t i = 0; i < authored->points.size(); ++i) {
        const auto p = authored->points[i],
                   q = authored->points[(i + 1) % authored->points.size()];
        auto layer = LayerNavigation::AgentFloor(allowed, p.y, 28);
        const auto old = layer.FindPath(p, q, 28, 296),
                   wide = layer.FindPath(p, q, 60, 296);
        const bool oldOk = !old.empty() && (old.back() - q).Length() < .01f;
        const bool wideOk = !wide.empty() && (wide.back() - q).Length() < .01f;
        if (oldOk && !wideOk) {
          ++narrower;
          std::printf("  radius 60 blocked %s[%zu]: (%.0f %.0f %.0f) -> (%.0f "
                      "%.0f %.0f), radius 28 passes\n",
                      id, i, p.x, p.y, p.z, q.x, q.y, q.z);
        }
      }
  Check(narrower == 0 || a.config.monsterRadius < 60,
        "configured Stitch radius keeps every previously reachable authored "
        "patrol leg");
  if (auto route = PatrolRouteAuthoring::Find(*a.world, "1f.exhibit")) {
    const auto connected =
        ReachableScenarioPatrol(allowed, {33, 0, -314}, route->points, 28);
    std::printf(
        "  first-floor exhibit route: %zu/%zu connected from radio arrival\n",
        connected.size(), route->points.size());
    for (auto p : route->points)
      std::printf("  authored exhibit %.0f %.0f %.0f free=%d\n", p.x, p.y, p.z,
                  allowed.IsFree(p, 28, 296));
    for (auto p : connected)
      std::printf("  connected exhibit %.0f %.0f %.0f\n", p.x, p.y, p.z);
  }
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
  Check(a.monsterObject->IsActiveInHierarchy() &&
        !GameRig::Find(*a.world,"stitch")->IsActiveInHierarchy(),
        "descent disables 1F component ticks and rendering while activating B1");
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
  a.space.obstacles.push_back(
      {{-a.space.halfWidth, start.y, -a.space.halfDepth},
       {a.space.halfWidth, start.y + 296, a.space.halfDepth},
       true});
  a.FilterScenarioPatrol();
  Check(a.brain->GetPatrolRoute(start.y).size() == 1,
        "new non-door obstruction invalidates the filtered patrol route");
  a.space.obstacles.back().enabled = false;
  a.FilterScenarioPatrol();
  Check(a.brain->GetPatrolRoute(start.y).size() == route.size(),
        "removing a non-door obstruction restores the original reachable "
        "patrol points");
  a.space.obstacles.pop_back();
  a.FilterScenarioPatrol();
  const auto beforeProgress = a.brain->Capture();
  auto advanced = beforeProgress;
  advanced.patrolIndex = 1;
  advanced.destination = route[1];
  a.brain->Restore(advanced);
  a.space.obstacles.push_back({{a.space.halfWidth + 100, start.y, 0},
                               {a.space.halfWidth + 200, start.y + 296, 100},
                               true});
  a.FilterScenarioPatrol();
  Check(a.brain->Capture().patrolIndex == 1 &&
            (a.brain->GetDestination() - route[1]).Length() < .01f,
        "connectivity recheck preserves progress along an unchanged patrol "
        "route");
  a.space.obstacles.pop_back();
  a.brain->Restore(beforeProgress);
  a.FilterScenarioPatrol();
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
  Check(a.monsterObject == GameRig::Find(*a.world, "stitch") &&
            a.levelScenario->chapter == 1,
        "new run returns to first-floor actor");
}
