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
  {
    // Stitch access (Docs/Stitch_출입제한_설계.md): the toilets are no-entry
    // rooms; their entrance doors stay ordinary doors he knocks down (v5
    // 5.1.3); stall doors inside are never his; a keycard door is a wall until
    // the player first opens it.
    // Stall doors (designID "*.stall*") lie wholly inside the toilets.
    int stalls = 0, blockedStalls = 0;
    for (const auto &b : a.contentScene->gameplay)
      if (b.door && b.item.designID.find(".stall") != std::string::npos)
        ++stalls, blockedStalls += a.StitchDoorBlocked(b);
    std::printf("  toilet stall doors out of Stitch's reach: %d/%d\n", blockedStalls, stalls);
    Check(blockedStalls == stalls, "every toilet stall door is out of Stitch's reach");
    // Each entrance door: one side in the toilet, the other in the corridor.
    const auto sides = [&](const ContentItem &i) {
      const bool thinX = i.halfExtents.x < i.halfExtents.z;
      const float d = (thinX ? i.halfExtents.x : i.halfExtents.z) + a.config.monsterRadius + 12;
      const auto side = [&](float sign) {
        Vector3 local{};
        (thinX ? local.x : local.z) = sign * d;
        auto w = i.transform.ToMatrix().TransformPoint(local);
        w.y = a.config.floorHeights[a.config.FloorAt(i.transform.position.y)];
        return w;
      };
      return std::pair{side(1), side(-1)};
    };
    bool entrances = true;
    Vector3 corridor{}, toilet{};
    for (const char *id : {"toilet.f", "toilet.m"}) {
      auto *door = a.ScenarioBinding(id);
      if (!door || !door->door || a.StitchDoorBlocked(*door)) {
        entrances = false;
        continue;
      }
      const auto [front, back] = sides(door->item);
      entrances = entrances && a.InStitchNoEntry(front) != a.InStitchNoEntry(back);
      corridor = a.InStitchNoEntry(front) ? back : front;
      toilet = a.InStitchNoEntry(front) ? front : back;
    }
    Check(entrances, "toilet entrance doors join a no-entry room to the corridor and stay "
                     "doors Stitch can knock down");
    if (auto *card = a.ScenarioBinding("stairs.door"); card && card->door) {
      const auto saved = card->door->state;
      card->door->state.unlockedOnce = false;
      card->door->state.broken = false;
      const bool before = a.StitchDoorBlocked(*card);
      card->door->state.unlockedOnce = true;
      const bool after = a.StitchDoorBlocked(*card);
      card->door->state = saved;
      Check(before && !after, "a keycard door blocks Stitch only until the player first opens it");
    }
    const auto patrolNav = a.StitchNavigation(StitchState::Patrol),
               chaseNav = a.StitchNavigation(StitchState::Chase);
    const auto key = LayerNavigation::Key(a.space, 28, 296);
    Check(LayerNavigation::Key(patrolNav, 28, 296) == key &&
              LayerNavigation::Key(chaseNav, 28, 296) == key,
          "Stitch navigation only toggles doors: the cached grid is never rebuilt");
    auto layer = LayerNavigation::AgentFloor(chaseNav, corridor.y, 28);
    bool entered = false;
    for (const auto &p : layer.FindPath(corridor, toilet, 28, 296))
      entered = entered || a.InStitchNoEntry(p);
    Check(!entered, "a chase route toward a player in the toilet never enters it");
    // Step 3: the goal is moved, not the destination. A sound in the toilet
    // sends him to the spot outside that toilet's own entrance, where he
    // listens (v5 suspicion flow) without ever stepping inside.
    const Vector3 approach = a.StitchApproach(toilet);
    Check(!a.InStitchNoEntry(approach) && PrototypeMath::Distance(approach, corridor) < 1,
          "a goal in a toilet is walked to just outside its own entrance");
    {
      const auto saved = a.brain->Capture();
      Vector3 away = corridor - toilet;
      away.y = 0;
      away = away * (300.f / (std::max)(1.f, away.Length()));
      a.brain->Reset(corridor + away);
      a.brain->ChangeState(StitchState::Suspicious);
      auto heading = a.brain->Capture();
      heading.destination = toilet;
      a.brain->Restore(heading);
      StitchObservation far;
      far.playerPosition = corridor + away * 10.f;
      bool stepIn = false;
      int frames = 0;
      for (; frames < 900 && a.brain->GetAction() == StitchAction::Moving; ++frames) {
        a.brain->Step(far, 1.f / 60, a.config, a.StitchNavigation(a.brain->GetState()));
        stepIn = stepIn || a.InStitchNoEntry(a.brain->GetPosition());
      }
      const Vector3 at = a.brain->GetPosition();
      std::printf("  suspicious Stitch at the toilet: %d frames, (%.0f %.0f %.0f), %.0f cm from the entrance spot\n",
                  frames, at.x, at.y, at.z, PrototypeMath::Distance(at, approach));
      Check(!stepIn && a.brain->GetAction() == StitchAction::Listening &&
                PrototypeMath::Distance(at, approach) < 60 &&
                PrototypeMath::Distance(a.brain->GetDestination(), toilet) < 1,
            "a sound in the toilet: Stitch walks to its entrance and listens there, never inside");
      a.brain->Restore(saved);
    }
    {
      // Step 4: chased into the toilet, Stitch waits at its entrance spot,
      // then gives up and patrols (R3). Leaving the toilet ends the wait.
      const auto saved = a.brain->Capture();
      const auto savedScenario = s;
      const Vector3 savedPlayer = a.player->GetPosition();
      s.visible = true; // he is not on stage yet at this point of the run
      s.scriptMonster = false;
      s.knockID.clear();
      s.doorWaitID.clear();
      s.flags["chase"] = true;
      a.brain->Reset(approach);
      a.brain->ChangeState(StitchState::Chase);
      a.player->Teleport(toilet);
      const float dt = 1.f / 60;
      a.StepBarrierWait(dt);
      const bool waiting = !s.doorWaitID.empty() &&
                           a.CurrentStitchControl() == BabyDollApplication::StitchControl::BarrierWait &&
                           a.brain->GetAction() == StitchAction::Waiting;
      a.player->Teleport(corridor + (corridor - toilet) * 3.f);
      a.StepBarrierWait(dt);
      const bool released = s.doorWaitID.empty() && a.brain->GetState() == StitchState::Chase;
      a.player->Teleport(toilet);
      for (float t = 0; t < s.Tune("cardDoorWaitSeconds", 3) + .2f; t += dt)
        a.StepBarrierWait(dt);
      std::printf("  toilet stand-off: waiting %d, released when the player left %d, then %s\n",
                  int(waiting), int(released), a.brain->GetState() == StitchState::Patrol ? "patrol" : "still pursuing");
      Check(waiting && released && a.brain->GetState() == StitchState::Patrol && s.doorWaitID.empty() &&
                !s.Flag("chase"),
            "chased into a toilet: Stitch waits at its entrance, gives up to patrol, and stops "
            "waiting if the player comes out");
      a.player->Teleport(savedPlayer);
      s = savedScenario;
      a.brain->Restore(saved);
    }
    {
      // Step 5 (R7): a lure in a toilet calls Stitch to its entrance only.
      // Once he listens there for it, it is marked unreachable (its sound no
      // longer calls him) and he never breaks it through the wall.
      ContentGameplayBinding *doll = nullptr;
      for (auto &b : a.contentScene->gameplay)
        if (!doll && b.item.behavior == ContentBehavior::Lure && !b.destroyed)
          doll = &b;
      Check(doll != nullptr, "a lure is placed for the toilet lure check");
      if (doll) {
        const auto saved = a.brain->Capture();
        const auto savedScenario = s;
        const auto savedLure = doll->lurePosition;
        const float savedRemaining = doll->lureRemaining;
        doll->lurePosition = toilet;
        a.brain->Reset(approach);
        a.brain->ChangeState(StitchState::Suspicious);
        auto listening = a.brain->Capture();
        listening.destination = toilet;
        listening.action = StitchAction::Listening;
        a.brain->Restore(listening);
        const float sounding = (std::max)(0.f, doll->item.lureSoundStart) + .1f;
        s.lures.clear();
        s.lures.push_back({doll->item.designID, sounding, 1, 5, false});
        PrototypeCommand command;
        a.StepScenario(command, 1.f / 120);
        const bool marked = s.lures.size() == 1 && s.lures.back().unreachable;
        Check(marked && !doll->destroyed,
              "a toilet lure is investigated from the entrance, then ignored, and never broken through the wall");
        LevelScenario copy;
        Check(copy.Decode(s.Encode()) && copy.lures.size() == 1 && copy.lures.back().unreachable,
              "an unreachable lure survives the checkpoint roundtrip");
        doll->lurePosition = savedLure;
        doll->lureRemaining = savedRemaining;
        s = savedScenario;
        a.brain->Restore(saved);
      }
    }
    {
      // Step 6: the load check. This map passes; a patrol point dragged into
      // a toilet fails it (and so would fail the level load).
      Check(a.ValidateStitchAccess(), "the scenario map passes the Stitch no-entry load check");
      GameObject *marker = nullptr;
      for (const auto &object : a.world->GetGameObjects()) // the Play world, as the check uses
        if (auto *route = object->GetComponent<PatrolRouteComponent>(); !marker && route)
          if (auto points = PatrolRouteAuthoring::Points(*route); !points.empty())
            marker = points.front();
      Check(marker != nullptr, "a placed patrol point exists for the load check");
      if (marker) {
        auto *transform = marker->GetComponent<TransformComponent>();
        auto *parent = marker->GetParent() ? marker->GetParent()->GetComponent<TransformComponent>() : nullptr;
        Matrix4x4 inverse;
        const Vector3 savedLocal = transform->GetPosition();
        if (parent && parent->GetWorldMatrix().GetAffineInverse(inverse)) {
          transform->SetPosition(inverse.TransformPoint(toilet));
          const bool rejected = !a.ValidateStitchAccess();
          transform->SetPosition(savedLocal);
          Check(rejected && a.ValidateStitchAccess(),
                "a patrol point inside a toilet fails the load check");
        }
      }
    }
  }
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
