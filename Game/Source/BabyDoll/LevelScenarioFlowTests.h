#pragma once
#include "LevelScenarioTests.h"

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
                              {"point", "main hall west"},
                              {"point", "main hall east"},
                              {"move", "TRG01_09"},
                              {"move", "L1:e7l2ooiqoed2e"},
                              {"crawl", "L1:e7l2ooiqoed2e"},
                              {"move", "staff.lever"},
                              {"use", "staff.lever"},
                              {"move", "L1:lvab69m64p2g1"},
                              {"use", "L1:lvab69m64p2g1"},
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
                              {"crawl", "L2:4ekb8zeopjwyt"},
                              {"point", "B1F hall detour"},
                              {"point", "power entrance"},
                              {"move", "L2:cfjzi4gnmr9t4"},
                              {"crawl", "L2:cfjzi4gnmr9t4"},
                              {"move", "L2:radio_shelf"},
                              {"use", "L2:radio_shelf"},
                              {"move", "L2:j0gc3o2vmr954"},
                              {"crawl", "L2:j0gc3o2vmr954"},
                              {"move", "shutter.panel"},
                              {"move", "L2:datzrwb2mqkru"},
                              {"crawl", "L2:datzrwb2mqkru"},
                              {"point", "doll room bait"},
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
  std::size_t index = 0, waypoint = 0;
  float elapsed = 0, total = 0, footClock = 0, settle = 0;
  std::vector<Vector3> path;
  Vector3 goal;
  bool entered = false, pressed = false;
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  void Fail(BabyDollApplication &a, const std::string &reason) {
    auto p = a.player->GetPosition();
    std::fprintf(stderr,
                 "AI path %zu, enabled %d script %d lures %zu state %d "
                 "destination %.1f %.1f %.1f\n",
                 a.brain->GetPath().size(), int(a.aiEnabled),
                 int(a.levelScenario->scriptMonster),
                 a.levelScenario->lures.size(), int(a.brain->GetState()),
                 a.brain->GetDestination().x, a.brain->GetDestination().y,
                 a.brain->GetDestination().z);
    for (std::size_t n = 0; n < a.space.obstacles.size(); ++n) {
      auto &o = a.space.obstacles[n];
      auto dx = p.x - std::clamp(p.x, o.minimum.x, o.maximum.x),
           dz = p.z - std::clamp(p.z, o.minimum.z, o.maximum.z);
      if (o.enabled && p.y < o.maximum.y &&
          p.y + a.config.playerHeight > o.minimum.y &&
          dx * dx + dz * dz < a.config.playerRadius * a.config.playerRadius)
        std::fprintf(stderr,
                     "FAIL overlap %zu min %.1f %.1f %.1f max %.1f %.1f %.1f\n",
                     n, o.minimum.x, o.minimum.y, o.minimum.z, o.maximum.x,
                     o.maximum.y, o.maximum.z);
    }
    const auto monster = a.brain->GetPosition();
    std::fprintf(stderr,
                 "FAIL context time %.2f elapsed %.2f monster %.1f %.1f %.1f "
                 "dist %.1f action %d catch %.1f\n",
                 total, elapsed, monster.x, monster.y, monster.z,
                 PrototypeMath::Distance(monster, p), int(a.brain->GetAction()),
                 a.config.catchDistance);
    auto target = a.SelectInteraction();
    std::string chosen =
        target.kind == BabyDollApplication::InteractionKind::Authored
            ? a.contentScene->gameplay[target.index].item.designID
            : std::to_string(int(target.kind));
    std::fprintf(stderr,
                 "FLOW FAIL %zu %s %s: %s | p=(%.1f %.1f %.1f) chosen=%s "
                 "stage=%d deaths=%d\n",
                 index, actions[index].kind.c_str(), actions[index].id.c_str(),
                 reason.c_str(), p.x, p.y, p.z, chosen.c_str(),
                 a.levelScenario->stage, a.deaths);
    std::fprintf(stderr,
                 "Flow route diagnostic: goal %.1f %.1f %.1f, waypoint "
                 "%zu/%zu, speed %.1f, settle %.2f\n",
                 goal.x, goal.y, goal.z, waypoint, path.size(),
                 a.player->GetSpeed(), settle);
    for (auto &b : a.contentScene->gameplay)
      if (b.door && !b.door->IsPassable() &&
          std::abs(b.item.transform.position.y - p.y) < 250)
        std::fprintf(stderr, "Closed door %s locked=%d at %.1f %.1f\n",
                     b.item.designID.c_str(), int(b.door->state.locked),
                     b.item.transform.position.x, b.item.transform.position.z);
    throw std::runtime_error("normal input flow blocked: " + actions[index].id);
  }
  void Next(BabyDollApplication &a) {
    const auto p = a.player->GetPosition();
    std::printf("FLOW PASS %zu %s %s | t=%.1f p=(%.1f %.1f %.1f) stage=%d\n",
                index, actions[index].kind.c_str(), actions[index].id.c_str(),
                total, p.x, p.y, p.z, a.levelScenario->stage);
    std::fflush(stdout);
    ++index;
    elapsed = settle = 0;
    entered = pressed = false;
    path.clear();
    waypoint = 0;
  }
  void Look(BabyDollApplication &a, const Vector3 &target) {
    for (int n = 0; n < 2; ++n) {
      a.Present(1.f / 120);
      const auto eye = a.camera->GetGameObject()
                           ->GetComponent<TransformComponent>()
                           ->GetPosition();
      const auto d = target - eye;
      a.orbit->ApplyRemoteLook(
          std::atan2(d.x, d.z) * 57.2957795f,
          std::clamp(std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f,
                     -45.f, 65.f));
    }
  }
  void Tick(BabyDollApplication &a) {
    if (index >= actions.size())
      return;
    constexpr float dt = 1.f / 120;
    elapsed += dt;
    total += dt;
    footClock += dt;
    if (a.deaths)
      Fail(a, "caught during normal traversal");
    auto &action = actions[index];
    auto &s = *a.levelScenario;
    PrototypeCommand command;
    const auto *item = s.Find(action.id);
    if (!entered) {
      entered = true;
      std::printf("FLOW BEGIN %zu %s %s\n", index, action.kind.c_str(),
                  action.id.c_str());
      std::fflush(stdout);
    }
    bool complete = false;
    if (action.kind == "wait")
      complete = elapsed >= action.seconds;
    else if (action.kind == "flag")
      complete = s.Flag(action.id);
    else if (action.kind == "chapter")
      complete = s.chapter == 2;
    else if (action.kind == "drop") {
      if (!a.inventory->Get(1))
        complete = true;
      else if (!pressed) {
        for (int n = 0; n < 12; ++n) {
          a.orbit->ApplyRemoteLook(n * 30.f, 12);
          a.Present(1);
          if (a.SelectInteraction().kind ==
              BabyDollApplication::InteractionKind::None) {
            command.interact = true;
            pressed = true;
            break;
          }
        }
      }
      if (elapsed > 3)
        Fail(a, "no clear view for normal item placement");
    } else if (action.kind == "confine") {
      if (s.Flag("confined"))
        complete = true;
      else if (a.ScenarioCondition("monsterInside:doll.room") && !pressed) {
        s.intents.push_back("shutter|" + action.id);
        pressed = true;
      }
      if (elapsed > action.seconds)
        Fail(a, "lure did not bring creature inside warehouse");
    } else if (action.kind == "generate") {
      auto &m = s.mini;
      s.cursor = {m.ballX, m.ballY};
      if (s.Flag("elevator.power"))
        complete = true;
      else if (footClock > .2f && m.mode == "generator" &&
               std::abs((m.marker > 1 ? 2 - m.marker : m.marker) - m.target) <
                   .02f) {
        command.interact = true;
        footClock = 0;
      }
      if (elapsed > action.seconds)
        Fail(a, "generator could not be completed");
    } else if (action.kind == "wiring") {
      auto &m = s.mini;
      if (s.Flag("belt.up"))
        complete = true;
      else if (footClock > .2f && m.mode == "convpanel") {
        command.feet.push_back(m.running ? m.colors[m.permutation[m.index]]
                                         : 0);
        footClock = 0;
      }
      if (elapsed > action.seconds)
        Fail(a, "wiring could not be completed");
    } else if (action.kind == "clear") {
      complete = a.progress.stage == EscapeStage::Cleared;
      if (elapsed > action.seconds)
        Fail(a, "ending did not finish");
    } else if (action.kind == "close") {
      if (s.readID.empty())
        complete = true;
      else if (!pressed) {
        if (s.mini.mode == "secpanel" || s.mini.mode == "generator" ||
            s.mini.mode == "convpanel")
          s.intents.push_back("close");
        else
          command.interact = true;
        pressed = true;
      }
      if (elapsed > 4)
        Fail(a, "close input did not dismiss the interaction");
    } else if (action.kind == "hide") {
      auto *binding = a.ScenarioBinding(action.id);
      if (!binding || binding->table < 0)
        Fail(a, "missing hiding table");
      auto *table = a.tables[binding->table];
      Look(a, table->center + Vector3{0, 80, 0});
      command.interactHeld = true;
      if (!pressed && elapsed > .6f && s.cut <= 0) {
        auto selected = a.SelectInteraction();
        if (selected.kind == BabyDollApplication::InteractionKind::Table &&
            selected.index == binding->table) {
          command.interact = true;
          pressed = true;
        }
      }
      auto exits = table->AvailableExits(a.space);
      auto best =
          std::max_element(exits.begin(), exits.end(), [&](auto x, auto y) {
            return PrototypeMath::Distance(x, a.brain->GetPosition()) <
                   PrototypeMath::Distance(y, a.brain->GetPosition());
          });
      if (pressed && elapsed >= action.seconds && s.cut <= 0 &&
          best != exits.end() &&
          PrototypeMath::Distance(*best, a.brain->GetPosition()) > 220) {
        auto d = *best - table->center;
        a.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, 12);
        command.interactHeld = false;
        complete = a.player->GetMode() == PlayerMode::Moving;
      }
      if (elapsed > 50)
        Fail(a, "hiding / safe exit did not finish");
    } else if (action.kind == "move" || action.kind == "point") {
      if (item && item->behavior != ContentBehavior::None &&
          item->behavior != ContentBehavior::Passage &&
          PrototypeMath::Distance(a.player->GetPosition(),
                                  item->transform.position) <
              item->interactionRadius * .8f) {
        a.Simulate({}, dt);
        a.Present(dt);
        a.PresentScenarioCamera();
        if (a.player->GetSpeed() < 8)
          Next(a);
        return;
      }
      if (path.empty()) {
        if (action.kind == "point")
          goal = action.id == "power entrance"    ? Vector3{700, -1280, 180}
                 : action.id == "B1F hall detour" ? Vector3{850, -1280, -200}
                 : action.id == "doll room bait"  ? Vector3{-605, -1280, 440}
                 : action.id == "main hall west"  ? Vector3{-400, 0, -100}
                 : action.id == "main hall east"  ? Vector3{100, 0, -150}
                                                  : Vector3{-525, 0, 400};
        else {
          if (!item)
            Fail(a, "missing design ID");
          goal = item->transform.position;
          if (item->behavior == ContentBehavior::Passage) {
            auto m = item->transform.ToMatrix();
            auto start = m.TransformPoint(item->entryPoint),
                 end = m.TransformPoint(item->exitPoint);
            goal = PrototypeMath::Distance(a.player->GetPosition(), start) <
                           PrototypeMath::Distance(a.player->GetPosition(), end)
                       ? start
                       : end;
          }
          goal.y = a.player->GetPosition().y;
        }
        GameplaySpace planning = a.space;
        for (auto &b : a.contentScene->gameplay)
          if (b.door && !b.door->state.locked &&
              b.obstacle < planning.obstacles.size() &&
              !(b.item.role == "shutter" && s.shutters[b.item.designID].closed))
            planning.obstacles[b.obstacle].enabled = false;
        path = planning.FindPath(a.player->GetPosition(), goal,
                                 a.config.playerRadius, a.config.playerHeight);
        if (path.empty())
          Fail(a, "no reachable path with current doors and collision");
        if ((path.back() - goal).Length() >
            (item ? item->interactionRadius : 30) + 10)
          Fail(a, "path ends outside interaction range");
        goal = path.back();
      }
      const auto p = a.player->GetPosition();
      if (action.kind == "point" && PrototypeMath::Distance(p, goal) < 35) {
        Next(a);
        return;
      }
      if (item && item->behavior == ContentBehavior::Passage &&
          PrototypeMath::Distance(p, goal) < 30) {
        Next(a);
        return;
      }
      while (waypoint + 1 < path.size() &&
             PrototypeMath::Distance(p, path[waypoint]) < 15)
        ++waypoint;
      Vector3 destination = path[waypoint];
      for (std::size_t i = waypoint + 1; i < path.size(); ++i)
        if (a.space.CanTraverse(p, path[i], a.config.playerRadius,
                                a.config.playerHeight)) {
          destination = path[i];
          waypoint = i;
        }
      Vector3 delta = destination - p;
      a.orbit->ApplyRemoteLook(std::atan2(delta.x, delta.z) * 57.2957795f, 12);
      if (PrototypeMath::Distance(p, goal) < 24)
        settle += dt;
      else
        settle = 0;
      if (settle == 0 && footClock >= .18f && s.cut <= 0) {
        command.feet.push_back(a.player->GetLastFoot() == 0 ? 1 : 0);
        footClock = 0;
      }
      if (settle > .9f && a.player->GetSpeed() < 8)
        complete = true;
      const float steering = a.orbit->GetYaw();
      if (!a.space.CanTraverse(p, destination, a.config.playerRadius,
                               a.config.playerHeight))
        for (auto &b : a.contentScene->gameplay) {
          if (!b.door || b.door->state.targetOpen || b.door->state.locked ||
              (b.item.role == "shutter" && s.shutters[b.item.designID].closed))
            continue;
          if (PrototypeMath::Distance(p, b.item.transform.position) <
                  b.item.interactionRadius * .8f &&
              std::abs(p.y - b.item.transform.position.y) < 200) {
            Look(a,
                 b.item.transform.ToMatrix().TransformPoint(b.item.entryPoint));
            auto selected = a.SelectInteraction();
            if (selected.kind ==
                    BabyDollApplication::InteractionKind::Authored &&
                a.contentScene->gameplay[selected.index].item.designID ==
                    b.item.designID) {
              command.interact = true;
              command.feet.clear();
              break;
            }
            a.orbit->ApplyRemoteLook(steering, 12);
          }
        }
      if (elapsed > 45)
        Fail(a, "movement timeout");
    } else if (action.kind == "use" || action.kind == "crawl") {
      if (!item)
        Fail(a, "missing design ID");
      auto focus = item->transform.ToMatrix().TransformPoint(item->entryPoint);
      if (action.kind == "crawl") {
        auto end = item->transform.ToMatrix().TransformPoint(item->exitPoint);
        if (PrototypeMath::Distance(a.player->GetPosition(), end) <
            PrototypeMath::Distance(a.player->GetPosition(), focus))
          focus = end;
        focus.y += 60;
      }
      Look(a, focus);
      if (action.kind == "crawl" && a.traversal->IsActive()) {
        if (footClock >= .35f) {
          command.feet.push_back(a.traversal->GetLastFoot() == 0 ? 1 : 0);
          footClock = 0;
        }
      } else if (pressed)
        complete = true;
      else if (elapsed > (action.kind == "crawl" ? .01f : .6f) && s.cut <= 0) {
        const auto selected = a.SelectInteraction();
        bool match =
            action.kind == "crawl"
                ? selected.kind ==
                      BabyDollApplication::InteractionKind::Traversal
                : selected.kind ==
                          BabyDollApplication::InteractionKind::Authored &&
                      a.contentScene->gameplay[selected.index].item.designID ==
                          action.id;
        if (match) {
          command.interact = true;
          pressed = true;
        }
      }
      if (elapsed > 8)
        Fail(a, "T cannot select / complete the intended interaction");
    }
    if ((action.kind == "flag" || action.kind == "chapter") &&
        elapsed > action.seconds)
      Fail(a, "expected event never completed");
    a.Simulate(command, dt);
    if (action.kind == "move" && action.id == "TRG01_12" && s.chapter == 2)
      complete = true;
    if (action.kind == "crawl" && command.interact && !a.traversal->IsActive())
      Fail(a, "selected cabinet rejected traversal entry");
    a.Present(dt);
    a.PresentScenarioCamera();
    if (complete)
      Next(a);
  }
  void OnUpdate(const InputState &, float) override {
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("flow Play initialization failed");
    auto &a = *c->GetSession();
    a.paused = true;
    for (int i = 0; i < 12 && index < actions.size(); ++i)
      Tick(a);
    if (index == actions.size()) {
      LevelScenarioTests::Check(
          a.levelScenario->chapter == 2 &&
              a.progress.stage == EscapeStage::Cleared,
          "normal command flow reaches the final warehouse ending");
      fixture.editor->StopPlay(fixture.selection);
      fixture.engine->RequestExit();
      ++index;
    }
  }
  void OnGui() override { fixture.OnGui(); }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
