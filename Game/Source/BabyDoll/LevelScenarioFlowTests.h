#pragma once
#include "VoxelDollComponent.h"
#include "LevelScenarioTests.h"
#include "ScenarioPerformance.h"
#include "ContentAuthoring.h"
#include "GameRig.h"
#include "Prefab/Prefab.h"

// A normal-command traversal of the native editor Play clone. No test
// teleports, inventory grants, disabled collision, god mode, or direct quest
// state writes. This cannot replace manual Windows input/focus verification.
struct LevelScenarioFlowTests final : IApplication {
  struct Action {
    std::string kind, id;
    float seconds = 0;
  };
  LevelScenarioTests fixture;
  std::vector<Action> actions{{"wait", "intro", 9.3f},
                              {"move", "TRG01_02"},
                              {"move", "hall.route"},
                              {"move", "pamphlet"},
                              {"use", "pamphlet"},
                              {"wait", "read pamphlet", 1},
                              {"close", "pamphlet"},
                              {"flag", "radio.attack", 35},
                              {"move", "toilet.m"},
                              {"use", "toilet.m"},
                              {"wait", "door opening", .7f},
                              {"point", "male toilet"},
                              {"use", "toilet.m"},
                              {"move", "L1:hnqevqhjodvz4"},
                              {"crawl", "L1:hnqevqhjodvz4"},
                              {"move", "L1:lv4mvn4a4wfhy"},
                              {"hide", "L1:lv4mvn4a4wfhy", 35},
                              {"flag", "broken:break.table", 35},
                              {"point", "exhibit south aisle"},
                              {"point", "exhibit east"},
                              {"move", "TRG01_09"},
                              {"move", "L1:e7l2ooiqoed2e"},
                              {"crawl", "L1:e7l2ooiqoed2e"},
                              // The inner card reader needs the temporary staff card first.
                              {"move", "L1:lvab69m64p2g1"},
                              {"use", "L1:lvab69m64p2g1"},
                              {"point", "staff reader front"},
                              {"move", "staff.lever"},
                              {"use", "staff.lever"},
                              {"move", "L1:lv6spsc3lkr2a"},
                              {"use", "L1:lv6spsc3lkr2a"},
                              {"move", "stairs.door"},
                              {"use", "stairs.door"},
                              {"move", "TRG01_12"},
                              {"chapter", "B1F", 10},
                              {"move", "belt.top"},
                              {"use", "belt.top"},
                              {"wait", "belt down", 9},
                              {"drop", "carried chick"},
                              {"move", "L2:connector"},
                              {"use", "L2:connector"},
                              {"move", "connector.slot"},
                              {"use", "connector.slot"},
                              {"flag", "power", 2},
                              {"move", "L2:cardkey"},
                              {"use", "L2:cardkey"},
                              {"move", "L2:4ekb8zeopjwyt"},
                              {"patrolAhead", "400,1000,-550"},
                              {"crawl", "L2:4ekb8zeopjwyt"},
                              {"point", "power entrance"},
                              {"move", "L2:cfjzi4gnmr9t4"},
                              {"crawl", "L2:cfjzi4gnmr9t4"},
                              {"move", "L2:radio_shelf"},
                              {"use", "L2:radio_shelf"},
                              {"move", "L2:j0gc3o2vmr954"},
                              {"crawl", "L2:j0gc3o2vmr954"},
                              {"baitIfNeeded", "doll.shutter"},
                              {"move", "L2:datzrwb2mqkru"},
                              {"crawl", "L2:datzrwb2mqkru"},
                              {"point", "doll room bait"},
                              {"monsterNear", "doll.bait", 1500},
                              {"drop", "radio bait"},
                              {"move", "L2:datzrwb2mqkru"},
                              {"crawl", "L2:datzrwb2mqkru"},
                              {"move", "shutter.panel"},
                              {"use", "shutter.panel"},
                              {"confine", "doll.shutter", 40},
                              {"close", "shutter.panel"},
                              {"move", "generator"},
                              {"use", "generator"},
                              {"generate", "generator", 25},
                              {"flag", "elevator.power", 10},
                              {"wait", "power cutscene", 8},
                              {"move", "belt.panel"},
                              {"use", "belt.panel"},
                              {"wiring", "belt.panel", 8},
                              {"flag", "belt.up", 2},
                              {"move", "belt.bottom"},
                              {"use", "belt.bottom"},
                              {"wait", "belt up", 10},
                              {"move", "cargo.reader"},
                              {"use", "cargo.reader"},
                              {"clear", "ending", 25}};
  bool firstFloorOnly = false, witnessedHide = false;
  // Art independence: before Play, every feature gets new art through the
  // Inspector's replaceArt action, and the whole background (walls, floors,
  // decor meshes) is removed and replaced by one new environment model. The
  // full story must still play through: function never depends on art.
  static void ReplaceAllArt(World &world);
  explicit LevelScenarioFlowTests(bool firstOnly = false, bool artSwap = false);
  std::size_t index = 0, waypoint = 0;
  float elapsed = 0, total = 0, footClock = 0, settle = 0, maxWalkTilt = 0;
  bool dollWakeCleared = false;
  int walkTiltSamples = 0;
  std::vector<Vector3> path;
  Vector3 goal;
  bool entered = false, pressed = false;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override {
    ScenarioPerformance::enabled = true;
    return fixture.OnInitialize(e);
  }
  void Fail(BabyDollApplication &a, const std::string &reason);
  void Next(BabyDollApplication &a);
  void Look(BabyDollApplication &a, const Vector3 &target);
  void Tick(BabyDollApplication &a);
  void OnUpdate(const InputState &, float) override;
  void OnGui() override;
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
