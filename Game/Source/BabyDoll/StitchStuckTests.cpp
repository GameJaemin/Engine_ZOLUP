#include "StitchStuckTests.h"
#include "BabyDollApplication.h"
#include "Engine.h"
#include "HideTableComponent.h"
#include "LevelScenario.h"
#include "PlayerMoveComponent.h"
#include "PrototypeMapComponent.h"
#include "StitchBrainComponent.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

bool StitchStuckTests::OnInitialize(Engine &e) {
  fixture.mapPath = "Game/Content/Maps/L_1F_Exhibition.level.json";
  return fixture.OnInitialize(e);
}

namespace {
const char *StateName(StitchState s) {
  switch (s) {
  case StitchState::Patrol: return "patrol";
  case StitchState::Suspicious: return "suspicious";
  case StitchState::Chase: return "chase";
  }
  return "?";
}
const char *ActionName(StitchAction a) {
  static const char *names[] = {"moving", "waiting", "listening", "looking", "roaring", "smashing"};
  return names[int(a)];
}
} // namespace

void StitchStuckTests::OnUpdate(const InputState &, float) {
  auto *c = PrototypeMap::active;
  if (!c)
    return;
  c->Prepare();
  if (!c->IsReady())
    throw std::runtime_error("stitch stuck test: map failed");
  if (ran)
    return;
  ran = true;
  auto &a = *c->GetSession();
  auto &s = *a.levelScenario;
  a.paused = false;
  a.godMode = true; // he may reach the doll; keep running
  s.cut = 0;
  s.runs.clear();
  s.runs.push_back({"stuck.patrol", {"patrol|1f.hall"}});
  a.Simulate({}, 1.f / 60);
  const float dt = 1.f / 60;

  int roarLoops = 0, stuckCount = 0;
  // Runs Stitch's own AI for `seconds`; hold = keep use held (stay hidden).
  auto run = [&](const std::string &name, float seconds, bool hold) {
    int roars = 0;
    std::vector<Vector3> roarAt;
    StitchAction last = a.brain->GetAction();
    Vector3 windowStart = a.brain->GetPosition();
    float windowTime = 0, stuckFor = 0;
    bool reportedStuck = false;
    for (int f = 0; f < int(seconds / dt); ++f) {
      s.cut = 0;
      s.scriptMonster = false;
      s.visible = true;
      a.aiEnabled = a.monsterPlaced = true;
      PrototypeCommand command;
      command.interactHeld = hold;
      a.Simulate(command, dt);
      const auto action = a.brain->GetAction();
      if (action == StitchAction::Roaring && last != StitchAction::Roaring) {
        ++roars;
        roarAt.push_back(a.brain->GetPosition());
      }
      last = action;
      // Stuck: walking for 3 s (not arriving, not waiting) but moved < 30 cm.
      if (action == StitchAction::Moving) {
        windowTime += dt;
        if (windowTime >= 3) {
          const float moved = (a.brain->GetPosition() - windowStart).Length();
          // Standing at the doll (god mode keeps her uncaught) is not stuck.
          const float atDoll = (a.brain->GetPosition() - a.player->GetPosition()).Length();
          if (moved < 30 && atDoll > 120) {
            stuckFor += windowTime;
            if (!reportedStuck) {
              reportedStuck = true;
              ++stuckCount;
              const auto p = a.brain->GetPosition(), d = a.brain->GetDestination();
              std::printf("  STUCK %s: Stitch at (%.0f %.0f %.0f) %s, going to (%.0f %.0f %.0f), %.0f cm away, path %zu, moved %.0f cm in 3 s\n",
                          name.c_str(), p.x, p.y, p.z, StateName(a.brain->GetState()), d.x, d.y, d.z,
                          (d - p).Length(), a.brain->GetPath().size() - (std::min)(a.brain->GetPath().size(), a.brain->GetPathIndex()), moved);
              if (const auto *room = a.StitchNoEntryRoom(d))
                std::printf("      destination is inside no-entry room %s (%s) at (%.0f %.0f %.0f) half (%.0f %.0f %.0f)\n", room->designID.c_str(), room->id.c_str(),
                            room->transform.position.x, room->transform.position.y, room->transform.position.z, room->halfExtents.x, room->halfExtents.y, room->halfExtents.z);
              {
                const auto snap = a.brain->Capture();
                std::printf("      arrived %d unreachable %.2f speed %.0f hidden %d floor %d/%d\n", int(snap.movement.HasArrived()), snap.unreachableTime,
                            a.brain->GetSpeed(), int(a.player->GetMode() == PlayerMode::Hidden), a.config.FloorAt(a.player->GetPosition().y), a.config.FloorAt(p.y));
              }
              std::printf("      knock [%s] at (%.0f %.0f %.0f) roar %.1f, door wait [%s] %.1f, control %d\n", s.knockID.c_str(), s.knockPoint.x, s.knockPoint.y, s.knockPoint.z,
                          s.knockRoar, s.doorWaitID.c_str(), s.doorWait, int(a.CurrentStitchControl()));
              {
                const Vector3 approach = a.StitchApproach(d);
                std::printf("      approach (%.0f %.0f %.0f)\n", approach.x, approach.y, approach.z);
              }
              for (std::size_t k = 0; k < a.brain->GetPath().size(); ++k)
                std::printf("      path[%zu]%s (%.0f %.0f %.0f) no-entry %d\n", k, k == a.brain->GetPathIndex() ? "*" : " ", a.brain->GetPath()[k].x,
                            a.brain->GetPath()[k].y, a.brain->GetPath()[k].z, int(a.InStitchNoEntry(a.brain->GetPath()[k])));
            }
          }
          windowStart = a.brain->GetPosition();
          windowTime = 0;
        }
      } else {
        windowStart = a.brain->GetPosition();
        windowTime = 0;
      }
    }
    std::printf("  %s: %d roars, ends %s/%s at (%.0f %.0f %.0f), doll mode %d\n", name.c_str(), roars,
                StateName(a.brain->GetState()), ActionName(a.brain->GetAction()), a.brain->GetPosition().x,
                a.brain->GetPosition().y, a.brain->GetPosition().z, int(a.player->GetMode()));
    // Three or more roars within a few metres in one run: a roar loop.
    for (std::size_t i = 0; i + 2 < roarAt.size(); ++i)
      if ((roarAt[i] - roarAt[i + 2]).Length() < 300) {
        ++roarLoops;
        std::printf("  ROAR LOOP %s: roars %zu..%zu around (%.0f %.0f %.0f)\n", name.c_str(), i + 1, i + 3,
                    roarAt[i].x, roarAt[i].y, roarAt[i].z);
        break;
      }
  };
  // Each run starts clean: no knock or door stand-off left from the last one.
  auto clearDoors = [&] {
    s.knockID.clear();
    s.knockRoar = 0;
    s.knockTrapped = s.knockBroken = false;
    s.knockSkipID.clear();
    s.knockSkipTime = 0;
    s.doorWaitID.clear();
    s.doorWait = 0;
  };
  // A start he could really stand on: clear, outside the toilets, with a route to the target.
  auto validStart = [&](const Vector3 &around, const Vector3 &to) -> std::optional<Vector3> {
    for (float reach : {600.f, 450.f, 300.f, 800.f})
      for (float turn : {0.f, 90.f, -90.f, 45.f, -45.f, 180.f}) {
        const Vector3 dir = PrototypeMath::Direction(turn + std::atan2(around.x - to.x, around.z - to.z) * 57.2957795f);
        const Vector3 p = to + dir * reach;
        if (a.space.IsFree(p, a.config.monsterRadius, 296) && !a.InStitchNoEntry(p) &&
            !a.space.FindPath(p, to, a.config.monsterRadius + 12, 296).empty())
          return p;
      }
    return std::nullopt;
  };
  auto startChase = [&](const Vector3 &from, const Vector3 &to) {
    clearDoors();
    auto chase = a.brain->Capture();
    chase.movement.Reset(from, 0);
    chase.state = StitchState::Chase;
    chase.action = StitchAction::Moving;
    chase.actionTime = 0;
    chase.destination = to;
    a.brain->Restore(chase);
  };
  auto startPatrol = [&](const Vector3 &from) {
    clearDoors();
    auto patrol = a.brain->Capture();
    patrol.movement.Reset(from, 0);
    patrol.state = StitchState::Patrol;
    patrol.action = StitchAction::Moving;
    patrol.actionTime = 0;
    a.brain->Restore(patrol);
  };

  for (auto &b : a.contentScene->gameplay) {
    if (b.table < 0)
      continue;
    auto &prop = *a.tables[b.table];
    if (std::abs(prop.center.y) > 100)
      continue; // 1F only
    const auto exits = prop.AvailableExits(a.space, a.config.playerRadius, a.config.playerHeight);
    if (exits.empty()) {
      std::printf("  %s: no exit, skipped\n", b.item.designID.c_str());
      continue;
    }
    const std::string id = b.item.designID.empty() ? b.item.id : b.item.designID;
    Vector3 away = exits.front() - prop.center;
    away.y = 0;
    away = away / (std::max)(away.Length(), 1.f);
    const auto start = validStart(exits.front() + away * 600, exits.front());
    if (!start) {
      std::printf("  %s: no valid start for Stitch, skipped\n", b.item.designID.c_str());
      continue;
    }
    const Vector3 chaseFrom = *start;
    for (int uses : {1, 0}) {
      if (a.player->GetMode() == PlayerMode::Hidden)
        a.Interact(b.table);
      a.player->SetMode(PlayerMode::Moving);
      a.occupiedTable = -1;
      prop.Restore({uses, false, false});
      a.ApplyTableVisuals();
      a.TeleportForTest(exits.front());
      startChase(chaseFrom, exits.front());
      a.Interact(b.table);
      run(id + (uses ? " hidden fresh" : " hidden spent"), 30, true);
    }
    // Standing beside it, still, while he patrols past.
    if (a.player->GetMode() == PlayerMode::Hidden)
      a.Interact(b.table);
    a.player->SetMode(PlayerMode::Moving);
    a.occupiedTable = -1;
    prop.Restore({1, false, false});
    a.ApplyTableVisuals();
    a.TeleportForTest(exits.front());
    startPatrol(chaseFrom);
    run(id + " standing beside", 30, false);
  }
  // Desks that are not hiding spots: the doll pressed against one (or under it,
  // where it can be crawled under), Stitch chasing from 6 m.
  {
    std::vector<std::size_t> tableObstacles;
    for (auto *t : a.tables)
      tableObstacles.push_back(t->obstacleIndex);
    int desks = 0;
    for (std::size_t k = 0; k < a.space.obstacles.size() && desks < 40; ++k) {
      const auto &o = a.space.obstacles[k];
      const Vector3 size = o.maximum - o.minimum;
      if (!o.enabled || o.navigationDynamic || o.minimum.y > 20 || o.minimum.y < -20 || o.maximum.y < 60 ||
          o.maximum.y > 130 || size.x * size.z < 5000 ||
          std::find(tableObstacles.begin(), tableObstacles.end(), k) != tableObstacles.end())
        continue;
      const Vector3 middle = (o.minimum + o.maximum) * .5f;
      // A crawl-under desk: the doll under it; else the first clear side.
      std::optional<Vector3> doll;
      if (o.passHeight > 0)
        doll = Vector3{middle.x, 0, middle.z};
      for (const Vector3 side : {Vector3{0, 0, size.z * .5f + 35}, Vector3{0, 0, -size.z * .5f - 35},
                                 Vector3{size.x * .5f + 35, 0, 0}, Vector3{-size.x * .5f - 35, 0, 0}})
        if (!doll && a.space.IsFree(Vector3{middle.x, 0, middle.z} + side, a.config.playerRadius, a.config.playerHeight) &&
            !a.InStitchNoEntry(Vector3{middle.x, 0, middle.z} + side))
          doll = Vector3{middle.x, 0, middle.z} + side;
      if (!doll)
        continue;
      const Vector3 across = *doll - Vector3{middle.x, 0, middle.z};
      const auto from = validStart(*doll - across * 10, *doll);
      if (!from)
        continue;
      ++desks;
      a.player->SetMode(PlayerMode::Moving);
      a.occupiedTable = -1;
      a.TeleportForTest(*doll);
      startChase(*from, *doll);
      char name[96];
      std::snprintf(name, sizeof name, "desk %zu at (%.0f %.0f)%s", k, middle.x, middle.z, o.passHeight > 0 ? " under" : "");
      run(name, 25, false);
    }
    std::printf("  desks checked: %d\n", desks);
  }
  // Long patrol with the doll out of the way.
  a.player->SetMode(PlayerMode::Moving);
  a.occupiedTable = -1;
  a.TeleportForTest({-4500, 0, -2500});
  s.runs.push_back({"stuck.patrol2", {"patrol|1f.hall"}});
  startPatrol(a.brain->GetPosition());
  run("long patrol", 180, false);

  // A knock spot he cannot reach (inside the men's toilet, from outside):
  // he gives up after knockGiveUpSeconds instead of walking on the spot.
  bool gaveUp = false, walkedOn = false;
  if (a.ScenarioBinding("toilet.m")) {
    a.TeleportForTest({-4500, 0, -2500});
    startChase({-1528, 0, 1945}, {-371, 0, 2440});
    s.knockID = "toilet.m";
    s.knockPoint = {-1622, 0, 1936};
    s.knockApproachBest = 1e9f;
    s.knockApproachStall = 0;
    s.knockChase = true;
    const Vector3 before = a.brain->GetPosition();
    for (int f = 0; f < int(8 / dt) && !gaveUp; ++f) {
      s.cut = 0;
      s.scriptMonster = false;
      a.Simulate({}, dt);
      gaveUp = s.knockID.empty();
    }
    for (int f = 0; f < int(4 / dt); ++f)
      a.Simulate({}, dt);
    walkedOn = (a.brain->GetPosition() - before).Length() > 100;
    std::printf("  unreachable knock spot: gave up %d, then walked on %d (%.0f cm)\n", int(gaveUp), int(walkedOn),
                (a.brain->GetPosition() - before).Length());
  }
  LevelScenarioTests::Check(gaveUp && walkedOn, "a knock spot Stitch cannot reach is given up and he walks on");
  std::printf("  roar loops %d, stuck %d\n", roarLoops, stuckCount);
  LevelScenarioTests::Check(roarLoops == 0, "Stitch never roars again and again in one place");
  LevelScenarioTests::Check(stuckCount == 0, "Stitch never stands stuck while he should be walking");
  fixture.engine->RequestExit();
}
