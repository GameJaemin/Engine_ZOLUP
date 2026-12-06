#include "LayerNavigation.h"
#include "BeltPath.h"
// Included once by BabyDollApplication.cpp: game-only scenario adapter.
// State/rules live in LevelScenario.h; all presentation is replaceable
// ImGui/scene content.
ContentGameplayBinding *
BabyDollApplication::ScenarioBinding(const std::string &id) {
  for (auto &b : contentScene->gameplay)
    if (b.item.designID == id)
      return &b;
  return nullptr;
}
bool BabyDollApplication::ScenarioContains(const ContentItem &item,
                                           const Vector3 &p) const {
  Matrix4x4 inverse;
  if (!item.transform.ToMatrix().GetAffineInverse(inverse))
    return false;
  const Vector3 q = inverse.TransformPoint(p);
  return std::abs(q.x) <= item.halfExtents.x &&
         std::abs(q.y) <= item.halfExtents.y &&
         std::abs(q.z) <= item.halfExtents.z;
}
bool BabyDollApplication::ScenarioCondition(const std::string &text) const {
  if (!levelScenario)
    return false;
  auto &s = *levelScenario;
  for (auto token : LevelDesign::Split(text, ',')) {
    if (token.empty())
      continue;
    bool negate = token[0] == '!';
    if (negate)
      token.erase(0, 1);
    bool value = false;
    if (token == "chasing")
      value = brain->GetState() == StitchState::Chase;
    else if (token.starts_with("monsterInside:")) {
      auto *room = s.Find(token.substr(14));
      value =
          room && s.visible && ScenarioContains(*room, brain->GetPosition());
    } else if (token.starts_with("shutterClosed:")) {
      const auto it=s.shutters.find(token.substr(14));
      value=it!=s.shutters.end() && it->second.closed && !it->second.broken;
    } else if (token.starts_with("playerInside:")) {
      auto *room = s.Find(token.substr(13));
      value = room && ScenarioContains(*room, player->GetPosition());
    } else
      value = s.Flag(token);
    if (value == negate)
      return false;
  }
  return true;
}
void BabyDollApplication::ScenarioEvent(const std::string &event,
                                        const std::string &target) {
  if (!levelScenario)
    return;
  auto &s = *levelScenario;
  for (const auto &item : contentScene->document.items) {
    if (s.chapter == 1 && item.designID.starts_with("TRG02"))
      continue;
    if (s.chapter == 2 && item.designID.starts_with("TRG01"))
      continue;
    if (!item.enabled || item.triggerEvent != event ||
        (!item.triggerTarget.empty() && item.triggerTarget != target))
      continue;
    if (item.triggerOnce && s.fired.contains(item.designID))
      continue;
    if (!ScenarioCondition(item.triggerCondition))
      continue;
    s.fired.insert(item.designID);
    s.runs.push_back(
        {item.designID, LevelDesign::Split(item.triggerActions, '\n')});
  }
}
bool BabyDollApplication::InitializeScenario() {
  levelScenario = std::make_unique<LevelScenario>();
  auto &s = *levelScenario;
  s.Bind(contentScene->document);
  for (auto id : {"player.start", "monster.1", "monster.2", "b1.start",
                  "b1.landing", "belt.start", "belt.finish"})
    if (!s.Find(id)) {
      Log::Write(LogLevel::Error, "LevelScenario",
                 std::string("Missing required placement ") + id);
      return false;
    }
  std::filesystem::path rulesPath;
  if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/LevelDesign/Rules.json",
                              rulesPath))
    return false;
  std::ifstream rulesFile(rulesPath);
  std::string rulesText((std::istreambuf_iterator<char>(rulesFile)), {});
  rapidjson::Document rules;
  rules.Parse(rulesText.c_str());
  if (rules.HasParseError() || !rules.IsObject())
    return false;
  for (auto it = rules.MemberBegin(); it != rules.MemberEnd(); ++it)
    if (std::string(it->name.GetString()) != "version") {
      if (!it->value.IsNumber() || !std::isfinite(it->value.GetDouble()) ||
          it->value.GetDouble() <= 0 || it->value.GetDouble() > 10000)
        return false;
      s.tuning[it->name.GetString()] = it->value.GetFloat();
    }
  config.floorHeights.clear();
  for (auto &p : space.groundPatches)
    config.floorHeights.push_back(p.startHeight);
  std::sort(config.floorHeights.begin(), config.floorHeights.end());
  config.floorHeights.erase(
      std::unique(config.floorHeights.begin(), config.floorHeights.end()),
      config.floorHeights.end());
  config.maxSpeed = s.Tune("runSpeed", 400);
  config.minimumWalkSpeed = s.Tune("minimumWalkSpeed", 200);
  config.patrolSpeed = s.Tune("patrol1", 80);
  config.chaseSpeed = s.Tune("chase1", 160);
  config.suspiciousSpeed = s.Tune("investigate1", config.chaseSpeed);
  config.monsterRadius = s.Tune("monsterRadius", 28);
  // Keep a small clearance inside the source's 60cm visual footprint. Exact
  // 30cm tangencies trap movement between the photo table and the rear wall.
  config.playerRadius = s.Tune("playerRadius", 28);
  config.lureDuration = 10;
  config.lureDistance = s.Tune("lureSpeed", 50) * config.lureDuration;
  space.navigationCell = s.Tune("navigationCell", 20);
  exitGoalEnabled = false;
  hearing->SetV4Space(&space);
  for (auto &b : contentScene->gameplay) {
    if (b.door) {
      const bool open = b.item.triggerCondition == "열림";
      b.door->Restore({b.item.initiallyLocked && b.door->keyID != 0, open,
                       open ? 1.f : 0.f});
    }
  }
  // Source geometry is authoritative. Low passage volumes reject the 296cm
  // creature; cabinet links also require the player to enter the crawl action.
  for (const auto &item : contentScene->document.items) {
    if (item.soundPassThrough)
      for (auto &o : space.obstacles) {
        auto c = (o.minimum + o.maximum) * .5f;
        if ((c - item.transform.position).Length() < 2)
          o.blocksSound = false;
      }
    if (item.role == "passage")
      space.obstacles.push_back(
          {item.transform.position -
               Vector3{item.halfExtents.x, 150, item.halfExtents.z},
           item.transform.position +
               Vector3{item.halfExtents.x, 150, item.halfExtents.z},
           true, false,
           item.designID.starts_with("L1:") &&
                   item.designID != "L1:tnnifsh3oe1tb"
               ? 90.f
               : 140.f,
           false});
    if (item.role == "shutter")
      s.shutters[item.designID] = {};
  }
  for (auto &b : contentScene->gameplay)
    if ((b.door || b.table >= 0 || b.item.breakable) &&
        b.obstacle < space.obstacles.size())
      space.obstacles[b.obstacle].navigationDynamic = true;
  config.ambientIntensity = s.Tune("readableAmbient", .18f);
  config.directionalIntensity = s.Tune("readableFill", .10f);
  config.cameraDistance = s.Tune("cameraDistance", 240);
  config.runningCameraDistance = s.Tune("runningCameraDistance", 280);
  config.cameraShoulder = s.Tune("cameraShoulder", 5);
  orbit->Reset(player->GetPosition() + Vector3{0, 160, 0}, playerStartYaw,
               config);
  if (!scenarioAssistVisual)
    scenarioAssistVisual = Box("Chick assist cap", {0, 145, 0}, {58, 20, 50},
                               {1, .8f, .1f}, playerVisual, false);
  // Prepare grids during level loading, not during the first late chase.
  // Dynamic door/prop changes invalidate routes without rebuilding these grids.
  for (float floor : config.floorHeights)
    if (floor >= -1280) {
      auto navigation =
          LayerNavigation::AgentFloor(space, floor, config.monsterRadius);
      if (!navigation.groundPatches.empty())
        (void)LayerNavigation::Get(navigation, config.monsterRadius, 296);
    }

  aiEnabled = false;
  monsterPlaced = false;
  brain->Reset(s.Find("monster.1")->transform.position);
  s.visible = false;
  ScenarioEvent("start");
  RefreshScenarioVisuals();
  checkpoint.scenarioState = s.Encode();
  return true;
}
void BabyDollApplication::ScenarioBreak(const std::string &id) {
  auto &s = *levelScenario;
  s.flags["broken:" + id] = true;
  if (auto *b = ScenarioBinding(id)) {
    b->destroyed = true;
    if (b->door) {
      b->door->Restore({false, true, 1});
    }
    if (b->table >= 0) {
      tables[b->table]->Break();
      ApplyTableVisuals();
      if (occupiedTable == b->table)
        LeaveTable(true);
    }
    if (b->obstacle < space.obstacles.size())
      space.obstacles[b->obstacle].enabled = false;
  }
  PlayReplicatedCue("table_break", player->GetPosition());
}
bool BabyDollApplication::UseScenarioInteraction(ContentGameplayBinding &b) {
  auto &s = *levelScenario;
  const auto &i = b.item;
  const auto &role = i.role;
  if (b.destroyed)
    return true;
  if (role == "card1" || role == "card2") {
    s.flags[role] = true;
    b.acquired = true;
    s.subtitle = role == "card1"
                     ? "Temporary staff card acquired"
                     : "Master card permission acquired (hands remain free)";
    s.saveRequested = true;
    return true;
  }
  if (role == "slot") {
    if (s.Flag("power")) {
      s.subtitle = "The circuit is already connected";
      return true;
    }
    if (!inventory->Contains(102)) {
      s.subtitle = "Carry the connector to the broken wire ends";
      return true;
    }
    inventory->Consume();
    ScenarioEvent("signal", "power");
    return true;
  }
  if (role == "staffLever") {
    if (!s.Find("staff.room") ||
        !ScenarioContains(*s.Find("staff.room"), player->GetPosition())) {
      s.subtitle = "Use the handle from inside the staff room";
      return true;
    }
    if (auto *door = ScenarioBinding("staff.door")) {
      door->door->Restore({false, true, 1});
      s.flags["staff.opened"] = true;
    }
    return true;
  }
  if (role == "staffDoor" && !s.Flag("staff.opened")) {
    s.subtitle = "This door opens from the inside handle";
    return true;
  }
  if (role == "stairsDoor") {
    if (s.Flag("stairs.unlocked")) {
      b.door->Use(0);
      return true;
    }
    if (!s.Flag("card1")) {
      s.subtitle = "Temporary staff card required";
      return true;
    }
    s.flags["card1"] = false;
    s.flags["stairs.unlocked"] = true;
    b.door->Restore({false, true, 1});
    return true;
  }
  if (role == "cargo") {
    s.flags["cargo.inspected"] = true;
    if (!s.Flag("card2") || !s.Flag("elevator.power") || !s.Flag("belt.up")) {
      s.subtitle = "Cargo elevator requires power and the master card";
      return true;
    }
    if (!s.Flag("cargo.started")) {
      s.flags["cargo.started"] = true;
      s.scriptMonster = true;
      ScenarioEvent("signal", "cargo");
    }
    return true;
  }
  if (role == "generator" || role == "convpanel" || role == "secpanel" ||
      role == "pamphlet" || role == "sign" || role == "map") {
    if (role == "generator" && (!s.Flag("power") || !s.Flag("confined"))) {
      s.subtitle =
          "Connect power, then confine Stitch before operating the generator";
      return true;
    }
    if (role == "generator" && s.Flag("elevator.power")) {
      s.subtitle = "Elevator power is already online";
      return true;
    }
    if (role == "convpanel" &&
        (!s.Flag("power") || !s.Flag("card2") || !s.Flag("elevator.power"))) {
      s.subtitle =
          "Restore power, collect the card, and power the elevator first";
      return true;
    }
    if (role == "convpanel" && s.Flag("belt.up"))
      return true;
    s.readID = i.designID;
    if (role == "secpanel") s.flags["security.learned"] = true;
    s.mini.mode = role;
    s.mini.source = i.designID;
    if (role == "generator") {
      s.stage = 15;
      s.mini.successes = 0;
    }
    if (role == "convpanel") {
      s.stage = 17;
      s.mini.running = false;
      s.mini.index = 0;
    }
    SetCaptured(false);
    return true;
  }
  if (role == "beltDown" || role == "beltUp") {
    if (role == "beltUp" &&
        (!s.Flag("belt.up") || !s.Flag("card2") || !s.Flag("elevator.power"))) {
      s.subtitle = "Reverse the belt after powering the cargo elevator";
      return true;
    }
    if (role == "beltDown" && s.Flag("belt.up")) {
      s.subtitle = "The belt runs upward now";
      return true;
    }
    s.ride = role == "beltDown" ? 1.f : 2.f;
    s.rideID = i.designID;
    s.rideElapsed = 0;
    s.alarmCount = 0;
    s.stage = s.ride == 1 ? 4 : 18;
    s.scriptMonster = true;
    traversal->Reset(config.hangDuration);
    player->SetMode(PlayerMode::Moving);
    return true;
  }
  if (b.door) {
    if (role == "shutter" && s.shutters[i.designID].closed) {
      s.subtitle = "Use the security panel to raise the fire shutter";
      return true;
    }
    bool wasOpen = b.door->state.targetOpen;
    bool chasing = brain->GetState() == StitchState::Chase;
    if (!b.door->Use(inventory->Get(1))) {
      s.subtitle = "Locked";
      return true;
    }
    objectSounds->Trigger(i.id, "door", wasOpen ? "Close" : "Open",
                          i.transform.position);
    if (wasOpen) {
      s.closedID = i.designID;
      ScenarioEvent("close", i.designID);
      if (i.designID == "toilet.f" || i.designID == "toilet.m")
        ScenarioEvent("close", "toilets");
      const bool trap =
          i.designID == "staff.door" &&
          ScenarioCondition(
              "monsterInside:staff.room,!playerInside:staff.room");
      if (chasing || trap) {
        s.knockID = i.designID;
        s.knockTime = 0;
        s.knockCount = 0;
        // Approach the closed door from the creature's current side.
        auto delta = brain->GetPosition() - i.transform.position;
        s.knockPoint = i.transform.position;
        s.knockPoint.y = brain->GetPosition().y;
        if (i.halfExtents.x < i.halfExtents.z)
          s.knockPoint.x += (delta.x < 0 ? -1.f : 1.f) *
                            (i.halfExtents.x + config.monsterRadius + 12);
        else
          s.knockPoint.z += (delta.z < 0 ? -1.f : 1.f) *
                            (i.halfExtents.z + config.monsterRadius + 12);
        s.flags["chase"] = false;
      }
    }
    return true;
  }
  return false;
}
bool BabyDollApplication::UseScenarioDoor(ContentGameplayBinding &b, float) {
  if (!b.door || b.door->IsPassable())
    return false;
  if (b.item.role == "shutter" &&
      levelScenario->shutters[b.item.designID].closed)
    // Collision/pathfinding blocks this opening. Proximity alone must not
    // freeze travel past a neighbouring closed shutter; alarms drive bashing.
    return false;
  if (levelScenario->knockID == b.item.designID)
    return true;
  b.door->OpenForMonster(brain->GetState() == StitchState::Patrol);
  return !b.door->IsPassable();
}
bool BabyDollApplication::DropScenarioItem() {
  for (auto &b : contentScene->gameplay) {
    if (!b.acquired || !inventory->Contains(b.item.keyID))
      continue;
    b.item.transform.position = player->GetPosition() +
                                PrototypeMath::Direction(orbit->GetYaw()) * 55 +
                                Vector3{0, 20, 0};
    if (b.item.behavior != ContentBehavior::Lure) {
      inventory->Consume();
      b.acquired = false;
      return true;
    }
    if (!ReleaseLure())
      return false;
    b.lureRemaining = b.item.mechanismSeconds;
    b.lurePosition = b.item.transform.position - Vector3{0, 20, 0};
    levelScenario->lures.push_back(
        {b.item.designID, 0, 0, 0, b.item.role == "radio"});
    ScenarioEvent("signal", b.item.role == "radio" ? "radio" : "doll");
    if (levelScenario->chapter == 1) {
      ScenarioEvent("signal", "lure1");
    }
    return true;
  }
  return false;
}
// Returns true when this tick is fully owned by a sequence or belt ride.
bool BabyDollApplication::StepScenario(PrototypeCommand &command, float dt) {
  ScenarioPerformance::Scope profile("Scenario");
  auto &s = *levelScenario;
  s.time += dt;
  if (s.chapter == 2)
    if (const auto *room = s.Find("control.room"); room && ScenarioContains(*room, player->GetPosition()))
      s.flags["control.visited"] = true;
  auto &M = s.mini;
  config.catchDistance = s.Tune(s.chapter == 1 ? "catchDistance1" : "catchDistance2",130.f);
  config.patrolSpeed = s.Tune(s.chapter == 1 ? "patrol1" : "patrol2",
                              s.chapter == 1 ? 80.f : 160.f);
  config.chaseSpeed = s.Tune(s.chapter == 1 ? "chase1" : "chase2",
                             s.chapter == 1 ? 160.f : 320.f);
  config.suspiciousSpeed = s.Tune(
      s.chapter == 1 ? "investigate1" : "investigate2", config.chaseSpeed);
  s.flags["alarm.driving"] = false;
  if (player->GetMode() == PlayerMode::Hidden || traversal->IsHidden())
    s.flags["chase"] = false;
  if (s.chapter == 1) {
    const auto advance = [&](int stage, const char *objective) {
      if (s.stage < stage) {
        s.stage = stage;
        s.sectionDeaths = 0;
        s.objective = objective;
      }
    };
    if (s.stage == 6 && traversal->IsHidden())
      advance(7, "Follow the cabinet passage to the exhibition room");
    if (!s.Flag("glass.breached") && occupiedTable >= 0) {
      const auto *tutorial = ScenarioBinding("L1:lv4qmw2wxfogo");
      if (tutorial && tutorial->table == occupiedTable &&
          player->GetMode() == PlayerMode::Hidden) {
        s.flags["tutorial.hidden"] = true;
        advance(8, "Release interact to leave through the right-hand arrow");
      }
    }
    if (s.Flag("tutorial.hidden") && s.stage == 8 &&
        player->GetMode() == PlayerMode::Moving) {
      s.flags["tutorial.complete"] = true;
      advance(
          9,
          "Open-bottom tables are hiding places; solid display cases are not");
    }
    if (s.Flag("broken:break.table") && !s.moving && s.runs.empty())
      advance(
          11,
          "Wait in hiding, then cross the exhibition to the customer lounge");
    if (s.Flag("staff.opened") && !s.fired.contains("TRG01_10"))
      for (const auto &binding : contentScene->gameplay)
        if (binding.item.designID == "L1:lv6spsc3lkr2a" && binding.acquired &&
            inventory->Contains(binding.item.keyID))
          advance(14, "Place the wind-up chick inside the staff room, then "
                      "leave through its open shop-side door");
    if (s.stage == 12 && s.Find("staff.room") &&
        ScenarioContains(*s.Find("staff.room"), player->GetPosition()))
      advance(
          13,
          "Open the shop-side door from the inside and collect the staff card");
  }
  const auto point = [&](const std::string &id) {
    auto *i = s.Find(id);
    return i ? i->transform.position : player->GetPosition();
  };
  // UI intents are consumed exactly once, on the simulation clock.
  const auto intents = std::exchange(s.intents, {});
  for (auto &intent : intents) {
    auto parts = LevelDesign::Split(intent);
    auto op = parts[0];
    if (op == "close") {
      auto id = s.readID;
      s.readID.clear();
      M.mode.clear();
      ScenarioEvent("readClose", id);
      SetCaptured(true);
    } else if (op == "shutter" && parts.size() > 1) {
      auto *b = ScenarioBinding(parts[1]);
      if (b && b->item.role == "shutter") {
        auto &sh = s.shutters[parts[1]];
        if (!sh.broken) {
          sh.closed = !sh.closed;
          sh.bash = 0;
          if (sh.closed && parts[1] == "L2:k32b7y9emqtde") s.flags["control.secured"] = true;
          if (!sh.closed)
            b->door->Restore({false, true, 1});
          objectSounds->Trigger(b->item.id, "door",
                                sh.closed ? "Close" : "Open",
                                b->item.transform.position);
          if (sh.closed && parts[1] == "doll.shutter" &&
              ScenarioCondition("monsterInside:doll.room"))
            ScenarioEvent("signal", "confined");
        }
      }
    } else if (op == "press" && M.mode == "generator") {
      if (M.Press()) {
        PlayReplicatedCue("crate_bump", player->GetPosition());
        if (M.successes >= 5) {
          M.mode.clear();
          s.readID.clear();
          ScenarioEvent("signal", "generator.done");
          SetCaptured(true);
        }
      }
    } else if (op == "color" && parts.size() > 1 && M.mode == "convpanel") {
      auto *src = s.Find(M.source);
      int result =
          M.Input(parts[1] == "B" ? 0 : 1, src ? src->mechanismSeconds : 10);
      if (result == 1) {
        M.mode.clear();
        s.readID.clear();
        ScenarioEvent("signal", "belt.done");
        SetCaptured(true);
      }
      if (result == -2) {
        s.alarmTime = 4.5f;
        s.flags["alarm.generator"] = false;
        ScenarioEvent("signal", "belt.alarm");
      }
    }
  }
  if (!s.readID.empty()) {
    if (command.interact && M.mode == "generator")
      s.intents.push_back("press");
    else if (command.interact &&
             (M.mode == "pamphlet" || M.mode == "sign" || M.mode == "map"))
      s.intents.push_back("close");
    if (M.mode == "convpanel")
      for (int foot : command.feet)
        s.intents.push_back(foot == 0 ? "color|B" : "color|P");
    command = {};
    if (M.mode == "generator") {
      M.marker = std::fmod(M.marker + dt * .8f, 2.f);
      float triangle = M.marker > 1 ? 2 - M.marker : M.marker;
      M.ballX += M.vx * dt;
      M.ballY += M.vy * dt;
      if (M.ballX < .1f || M.ballX > .9f)
        M.vx = -M.vx;
      if (M.ballY < .1f || M.ballY > .9f)
        M.vy = -M.vy;
      bool tracking =
          std::hypot(s.cursor.x - M.ballX, s.cursor.y - M.ballY) < .12f;
      M.track = std::clamp(M.track + (tracking ? .8f : -.45f) * dt, 0.f, 1.f);
      // Keep the actual phase separate from the reflected indicator used for
      // timing.
      (void)triangle;
      s.alarmTime = 2.4f;
      s.flags["alarm.generator"] = true;
    }
    if (M.mode == "convpanel" && M.running) {
      M.time -= dt;
      if (M.time <= 0) {
        int result = M.Fail();
        if (result == -2) {
          s.alarmTime = 4.5f;
        s.flags["alarm.generator"] = false;
          ScenarioEvent("signal", "belt.alarm");
        }
      }
    }
    if (M.mode != "generator" && M.mode != "convpanel" && M.mode != "secpanel")
      return true;
  }
  // Runs own their sequence cursor, so interrupted one-shot events resume after
  // save/load.
  if (s.cut > 0)
    s.cut = std::max(0.f, s.cut - dt);
  if (s.moving && s.knockID.empty()) {
    auto snap = brain->Capture();
    const float speed = s.moveID == "radio.target"
                            ? s.Tune("radioApproachSpeed", 400)
                            : config.chaseSpeed;
    auto movementFloor = LayerNavigation::AgentFloor(
        space, config.floorHeights[config.FloorAt(brain->GetPosition().y)],
        config.monsterRadius);
    snap.movement.Step(point(s.moveID), speed, dt, config, movementFloor);
    brain->Restore(snap);
    s.moveTimeout -= dt;
    if (snap.movement.HasArrived()) {
      s.moving = false;
    } else if (s.moveTimeout <= 0) {
      s.moving = false;
      s.flags["movement.failed"] = true;
      s.subtitle =
          "Scenario movement blocked; inspect authored collision near " +
          s.moveID;
      Log::Write(LogLevel::Warning, "LevelScenario", s.subtitle);
    }
  }
  // A single ordered script interpreter; no code evaluation or external process
  // execution.
  for (auto &run : s.runs) {
    // Timed shots run in parallel with movement, rather than starting their
    // countdown after arrival and adding a second delay to the cinematic.
    run.wait -= dt;
    if (run.arrive && s.moving)
      continue;
    run.arrive = false;
    int budget = 32;
    while (run.wait <= 0 && run.next < run.lines.size() && budget-- > 0) {
      auto args = LevelDesign::Split(run.lines[run.next++]);
      if (args.empty() || args[0].empty())
        continue;
      auto a = [&](int n) -> std::string {
        return n < int(args.size()) ? args[n] : "";
      };
      auto num = [&](int n, float fallback) {
        try {
          return std::stof(a(n));
        } catch (...) {
          return fallback;
        }
      };
      auto op = a(0);
      if (op == "flag") {
        s.flags[a(1)] = a(2) != "0";
        if (a(1) == "head.severed")
          s.visible = false;
        if (a(1) == "chase") {
          auto snap = brain->Capture();
          snap.state = StitchState::Chase;
          snap.action = StitchAction::Moving;
          snap.destination = player->GetPosition();
          brain->Restore(snap);
          s.scriptMonster = false;
        }
      } else if (op == "say")
        s.subtitle = a(1);
      else if (op == "objective")
        s.objective = a(1);
      else if (op == "stage") {
        int stage = int(num(1, 1));
        if (stage != s.stage)
          s.sectionDeaths = 0;
        s.stage = stage;
      } else if (op == "wait") {
        run.wait = num(1, 1);
        break;
      } else if (op == "shot") {
        s.cameraID = a(1);
        s.cut = num(2, 2);
        s.subtitle = a(3);
        run.wait = s.cut;
        break;
      } else if (op == "spawn") {
        brain->Reset(point(a(1)));
        s.visible = true;
        s.flags["monster.active"] = true;
        s.scriptMonster = true;
      } else if (op == "move") {
        s.moveID = a(1);
        s.moving = true;
        s.scriptMonster = true;
        s.moveTimeout = 20;
        run.arrive = true;
        if (args.size() > 2) {
          // Optional parallel shot: movement completes during this locked view.
          s.cameraID = s.moveID;
          s.cut = run.wait = num(2, 8);
          s.subtitle = a(3);
        }
        break;
      } else if (op == "attack") {
        s.scriptMonster = true;
        s.moveID = a(1);
        auto snap = brain->Capture();
        snap.action = StitchAction::Smashing;
        brain->Restore(snap);
      } else if (op == "break")
        ScenarioBreak(a(1));
      else if (op == "patrol") {
        s.flags["chase"] = false;
        std::vector<Vector3> route;
        for (auto &id : LevelDesign::Split(a(1), ','))
          route.push_back(point(id));
        brain->SetPatrolRoute(route);
        brain->ChangeState(StitchState::Patrol);
        auto patrol = brain->Capture();
        patrol.action = StitchAction::Moving;
        patrol.actionTime = 0;
        brain->Restore(patrol);
        s.scriptMonster = false;
      } else if (op == "noise") {
        PlayReplicatedCue("glass_step", point(a(1)));
        hearing->Emit(point(a(1)), num(2, 1500), SoundKind::Forced, false,
                      config.FloorAt(player->GetPosition().y), false, false, 10,
                      StitchState::Suspicious);
      } else if (op == "heart")
        s.forceHeart = a(1) == "max";
      else if (op == "checkpoint")
        s.saveRequested = true;
      else if (op == "roar") {
        auto snap = brain->Capture();
        snap.action = StitchAction::Roaring;
        snap.actionTime = 0;
        brain->Restore(snap);
        s.scriptMonster = true;
        run.wait = config.roarTime;
        break;
      } else if (op == "chapter") {
        s.chapter = int(num(1, 2));
        s.stage = 1;
        s.inside.clear();
        s.knockID.clear();
        s.flags["chase"] = false;
        s.forceHeart = false;
        s.scriptMonster = false;
        s.visible = true;
        player->Teleport(point("b1.start"));
        brain->Reset(point("monster.2"));
        std::vector<const ContentItem *> nodes;
        for (auto &i : contentScene->document.items)
          if (i.role == "patrol2")
            nodes.push_back(&i);
        std::sort(nodes.begin(), nodes.end(),
                  [](auto *a, auto *b) { return a->order < b->order; });
        std::vector<Vector3> route;
        for (auto *n : nodes)
          route.push_back(n->transform.position);
        brain->SetPatrolRoute(
            route.empty()
                ? std::vector<Vector3>{point("monster.2"), point("b1.hall")}
                : route);
        config.patrolSpeed = s.Tune("patrol2", 160);
        config.chaseSpeed = s.Tune("chase2", 320);
        s.objective =
            "Inspect the cargo elevator, then take the descending belt";
      } else if (op == "clear") {
        progress.stage = EscapeStage::Cleared;
        clearTime = gameTime;
        paused = true;
        SetCaptured(false);
      }
    }
  }
  std::erase_if(s.runs, [](const auto &r) {
    return r.next >= r.lines.size() && r.wait <= 0 && !r.arrive;
  });
  if (s.Flag("ending") && !s.Flag("ending.started")) {
    s.flags["ending.started"] = true;
    ScenarioEvent("signal", "arrival");
  }
  if (s.ride > 0) {
    s.rideElapsed += dt;
    const bool up = s.ride == 2;
    auto a = point(up ? "belt.finish" : "belt.start"),
         b = point(up ? "belt.start" : "belt.finish");
    float duration = BeltPath::Length(a,b) / (up ? s.Tune("beltUpSpeed", 190)
                                            : s.Tune("beltDownSpeed", 260));
    float alpha = std::clamp(s.rideElapsed / duration, 0.f, 1.f);
    player->Teleport(BeltPath::Position(a, b, alpha));
    if (up) {
      int count =
          std::min(5, int(s.rideElapsed / s.Tune("beltAlarmInterval", 1.15f)));
      while (s.alarmCount < count) {
        ++s.alarmCount;
        ScenarioEvent("signal", "belt.warning");
        if (s.alarmCount == 5) {
          s.monsterBelt = 0;
          ScenarioEvent("signal", "belt.monster");
        }
      }
    }
    if (alpha >= 1) {
      s.ride = 0;
      player->Teleport(point(up ? "b1.top" : "b1.landing"));
      s.stage = up ? 21 : 5;
      s.scriptMonster = false;
      s.objective = up ? "Run to the powered cargo elevator"
                       : "Learn the security panel, then connect the power";
      s.saveRequested = !up;
    }
  }
  if (s.monsterBelt >= 0) {
    s.monsterBelt += dt;
    auto a = point("belt.finish"), b = point("belt.start");
    float alpha = std::clamp(
        s.monsterBelt / (BeltPath::Length(a,b) / s.Tune("monsterBeltSpeed", 300)),
        0.f, 1.f);
    auto snap = brain->Capture();
    snap.movement.Reset(BeltPath::Position(a, b, alpha), 180);
    brain->Restore(snap);
    s.visible = true;
    s.scriptMonster = true;
    if (alpha >= 1) {
      s.monsterBelt = -1;
      brain->Reset(point("b1.top"));
      brain->ChangeState(StitchState::Chase);
      s.flags["chase"] = true;
      s.scriptMonster = false;
    }
  }
  // Reach the blocked door before banging; the same rule serves both traps.
  if (!s.knockID.empty()) {
    auto *b = ScenarioBinding(s.knockID);
    if (!b || !b->door || b->door->state.targetOpen) {
      s.knockID.clear();
    } else {
      auto snap = brain->Capture();
      if (PrototypeMath::Distance(brain->GetPosition(), s.knockPoint) > 18) {
        auto movementFloor = LayerNavigation::AgentFloor(
            space, config.floorHeights[config.FloorAt(brain->GetPosition().y)],
            config.monsterRadius);
        snap.movement.Step(s.knockPoint, config.chaseSpeed, dt, config,
                           movementFloor);
        snap.action = StitchAction::Moving;
      } else {
        snap.action = StitchAction::Smashing;
        s.knockTime += dt;
        int count = int(s.knockTime / s.Tune("knockInterval", 1));
        if (count > s.knockCount) {
          s.knockCount = count;
          PlayReplicatedCue("door_knock", point(s.knockID));
        }
        if (count >= int(s.Tune("knockCount", 10))) {
          b->door->Restore({false, true, 1});
          s.knockID.clear();
          snap.state = StitchState::Patrol;
          snap.action = StitchAction::Moving;
        }
      }
      brain->Restore(snap);
    }
  }
  // Generator/belt alarms are explicit forced noises, separate from normal
  // hearing.
  if (s.alarmTime > 0) {
    s.alarmTime -= dt;
    auto target = point(s.Flag("alarm.generator") ? "generator" : "belt.panel");
    hearing->Emit(target, 99999, SoundKind::Forced, false,
                  config.FloorAt(target.y), false, false, 100,
                  StitchState::Suspicious);
    for (auto &[id, sh] : s.shutters)
      if (sh.closed && !sh.broken) {
        // Only the enclosing room's shutter or the alarm room's entrance
        // obstructs this alarm route. A neighbouring closed room is unrelated.
        if(const auto *door=s.Find(id);door&&!door->triggerTarget.empty()) {
          const auto *room=s.Find(door->triggerTarget);
          if(room&&!ScenarioContains(*room,brain->GetPosition())&&!ScenarioContains(*room,target))continue;
        }
        auto p = point(id);
        if (config.FloorAt(brain->GetPosition().y) == config.FloorAt(p.y) &&
            PrototypeMath::Distance(brain->GetPosition(), p) < 600) {
          Vector3 delta = brain->GetPosition() - p;
          delta.y = 0;
          float distance = std::max(1.f, delta.Length());
          if (distance > 130) {
            auto snap = brain->Capture();
            Vector3 approach = p + delta * (90.f / distance);
            approach.y = brain->GetPosition().y;
            auto movementFloor = LayerNavigation::AgentFloor(
                space,
                config.floorHeights[config.FloorAt(brain->GetPosition().y)],
                config.monsterRadius);
            snap.movement.Step(approach, config.chaseSpeed, dt, config,
                               movementFloor);
            brain->Restore(snap);
            s.flags["alarm.driving"] = true;
            continue;
          }
          // Keep saved damage in the original seconds unit. Generator noise
          // gives time to learn five timings; explicit belt alarms keep their
          // original threat rate and previously accumulated damage.
          sh.bash += dt*s.Tune("shutterBreakSeconds",3.2f)/s.ShutterBreakDuration(s.Flag("alarm.generator"));
          if(int(s.time)!=int(s.time-dt))PlayReplicatedCue("door_knock",p);
          if (sh.bash >= s.Tune("shutterBreakSeconds", 3.2f)) {
            sh.closed = false;
            sh.broken = true;
            ScenarioBreak(id);
          }
        }
      }
  }
  for (auto &l : s.lures) {
    l.elapsed += dt;
    l.next -= dt;
    auto *b = ScenarioBinding(l.id);
    if (!b)
      continue;
    if (l.radio && l.crackles < 5) {
      if (l.next <= 0) {
        ++l.crackles;
        l.next = .55f;
        PlayReplicatedCue("cymbal_toy", b->lurePosition);
      }
      continue;
    }
    hearing->Emit(b->lurePosition, b->item.mechanismRadius, SoundKind::Lure,
                  false, config.FloorAt(b->lurePosition.y), false, false, 1000,
                  StitchState::Suspicious);
    if (l.next <= 0) {
      l.next = 1;
      PlayReplicatedCue("lure_tick", b->lurePosition);
    }
  }
  std::erase_if(s.lures, [&](const auto &l) {
    auto *b = ScenarioBinding(l.id);
    return !b || l.elapsed >= b->item.mechanismSeconds || b->destroyed;
  });
  // Enter volumes are designer-authored Transforms, never fixed world
  // coordinates.
  if (s.cut <= 0 && s.ride <= 0)
    for (const auto &item : contentScene->document.items) {
      if (item.triggerEvent != "enter" || !item.enabled)
        continue;
      if ((s.chapter == 1 && item.designID.starts_with("TRG02")) ||
          (s.chapter == 2 && !item.designID.starts_with("TRG02")))
        continue;
      bool inside = ScenarioContains(item, player->GetPosition());
      if (inside && !s.inside.contains(item.designID)) {
        // Dispatch just this volume (other overlapping enter volumes retain
        // their own tests).
        const auto *script =
            item.triggerTarget.empty() ? &item : s.Find(item.triggerTarget);
        if (script &&
            (!script->triggerOnce || !s.fired.contains(script->designID)) &&
            ScenarioCondition(item.triggerCondition) &&
            ScenarioCondition(script->triggerCondition)) {
          s.fired.insert(script->designID);
          s.runs.push_back({script->designID,
                            LevelDesign::Split(script->triggerActions, '\n')});
        }
      }
      if (inside)
        s.inside.insert(item.designID);
      else
        s.inside.erase(item.designID);
    }
  for (const auto &i : contentScene->document.items)
    if (i.role == "oneway" && ScenarioContains(i, player->GetPosition())) {
      Matrix4x4 inverse;
      if (i.transform.ToMatrix().GetAffineInverse(inverse)) {
        auto q = inverse.TransformPoint(player->GetPosition());
        // Authored local +Z (exhibit) -> -Z (hall), including rotated
        // placements.
        if (q.z < 0) {
          q.z = -i.halfExtents.z - config.playerRadius - 5;
          player->Teleport(i.transform.ToMatrix().TransformPoint(q));
        }
      }
    }
  if (s.forceHeart)
    heart->OnDetected();
  monsterPlaced = s.visible;
  aiEnabled = s.visible && !s.scriptMonster && s.ride <= 0 &&
              s.monsterBelt < 0 && s.knockID.empty() &&
              !s.Flag("alarm.driving");
  if (s.saveRequested && s.cut <= 0 && s.runs.empty() && s.ride <= 0 &&
      player->GetMode() == PlayerMode::Moving &&
      space.IsFree(player->GetPosition(), config.playerRadius,
                   config.playerHeight)) {
    s.saveRequested = false;
    SaveCheckpoint(false);
  }
  RefreshScenarioVisuals();
  // Do not release the player before the radio attack is armed, even if a
  // designer changes the cinematic route or speed beyond its nominal shot.
  return s.cut > 0 || (s.moving && s.moveID == "radio.target") || s.ride > 0 ||
         progress.stage == EscapeStage::Cleared;
}
void BabyDollApplication::CacheScenarioVisuals() {
  scenarioVisualCache.clear();
  for (const auto &item : contentScene->document.items) {
    auto found = contentScene->runtimeRoots.find(item.id);
    if (found == contentScene->runtimeRoots.end())
      continue;
    auto *root = world->FindGameObject(found->second);
    if (!root)
      continue;
    auto &entry = scenarioVisualCache[item.designID];
    std::vector<GameObject *> nodes{root};
    for (std::size_t n = 0; n < nodes.size(); ++n) {
      if (auto *mesh = nodes[n]->GetComponent<StaticMeshComponent>();
          mesh && mesh->GetStaticMesh())
        entry.meshes.push_back(
            {nodes[n]->GetObjectID(), mesh->GetStaticMesh()});
      for (auto *child : nodes[n]->GetChildren())
        nodes.push_back(child);
    }
  }
  RefreshScenarioVisuals();
}
void BabyDollApplication::RefreshScenarioVisuals() {
  ScenarioPerformance::Scope profile("Visuals");
  if (!levelScenario || !contentScene)
    return;
  auto &s = *levelScenario;
  if (scenarioAssistVisual)
    scenarioAssistVisual->GetComponent<TransformComponent>()->SetScale(
        s.assist ? Vector3{.58f, .2f, .5f}
                 : Vector3{.00001f, .00001f, .00001f});
  for (const auto &item : contentScene->document.items) {
    auto it = contentScene->runtimeRoots.find(item.id);
    if (it == contentScene->runtimeRoots.end())
      continue;
    auto *root = world->FindGameObject(it->second);
    if (!root)
      continue;
    bool hide = item.role == "trigger" || item.role == "marker" ||
                item.role == "patrol2" || item.role == "room" ||
                item.role == "oneway" || s.Flag("broken:" + item.designID) ||
                (item.role == "endingArt" && !s.Flag("ending")) ||
                (item.role == "headProp" && !s.Flag("head.severed"));
    if (item.role == "stateVisual" && !ScenarioCondition(item.triggerCondition)) hide = true;
    float visualY = item.transform.position.y;
    const bool endingSet = item.designID.starts_with("ending.");
    bool inactive = (s.chapter == 1 ? visualY < -100 : visualY > -100) ||
                    (endingSet != s.Flag("ending"));
    if (auto *b = ScenarioBinding(item.designID)) {
      if (b->item.behavior == ContentBehavior::Lure && b->acquired) {
        visualY = inventory->Contains(b->item.keyID) ? player->GetPosition().y
                                                     : b->lurePosition.y;
        inactive = (s.chapter == 1 ? visualY < -100 : visualY > -100) ||
                   s.Flag("ending");
      }
      if (b->destroyed)
        hide = true;
      if ((item.role == "card1" || item.role == "card2") && b->acquired)
        hide = true;
      if (b->item.role == "shutter") {
        auto &sh = s.shutters[item.designID];
        if (sh.closed && !sh.broken) {
          hide=true;
          b->door->Restore({true, false, 0});
          if (b->obstacle < space.obstacles.size())
            space.obstacles[b->obstacle].enabled = true;
        } else if (sh.broken) {
          b->door->Restore({false, true, 1});
        }
      }
    }
    hide = hide || inactive;
    if (auto cached = scenarioVisualCache.find(item.designID);
        cached != scenarioVisualCache.end() && cached->second.visible == hide) {
      for (auto &[id, original] : cached->second.meshes)
        if (auto *node = world->FindGameObject(id))
          if (auto *mesh = node->GetComponent<StaticMeshComponent>())
            mesh->SetStaticMesh(hide ? nullptr : original);
      cached->second.visible = !hide;
    }
    if (hide)
      root->GetComponent<TransformComponent>()->SetScale(
          {.00001f, .00001f, .00001f});
    else
      root->GetComponent<TransformComponent>()->SetScale(
          item.role == "playCeiling" ? Vector3{1, 1, 1} : item.transform.scale);
    if(!hide && item.role=="beltPart") {
      const auto a=s.Find("belt.start")->transform.position,b=s.Find("belt.finish")->transform.position;
      float t=std::fmod(s.time*s.Tune(s.Flag("belt.up")?"beltUpSpeed":"beltDownSpeed",s.Flag("belt.up")?190.f:260.f)/BeltPath::Length(a,b)+item.order*.173f,1.f);
      if(s.Flag("belt.up"))t=1-t;
      root->GetComponent<TransformComponent>()->SetPosition(BeltPath::Position(a,b,t)+Vector3{0,15,0});
    }
    if (auto *light = root->GetComponent<PointLightComponent>()) {
      if(item.role=="securityIndicator")light->SetEnabled(true);
      else if(item.role=="generatorAlarm")light->SetEnabled(s.mini.mode=="generator" || (s.alarmTime>0&&s.Flag("alarm.generator")));
      else if(item.role=="panelAlarm")light->SetEnabled(s.alarmTime>0&&!s.Flag("alarm.generator"));
      else if (item.role == "beltAlarm")
        light->SetEnabled(s.alarmCount >= item.order);
      else if (item.role == "endingLight")
        light->SetEnabled(
            s.Flag("ending.lights." + std::to_string(item.order)));
      else if (item.role == "powerIndicator" ||
               item.role == "elevatorIndicator") {
        light->SetEnabled(true);
        light->SetColor(
            s.Flag(item.role == "powerIndicator" ? "power" : "elevator.power")
                ? Vector3{.05f, 1, .1f}
                : Vector3{1, .05f, .02f});
      } else if (item.transform.position.y < -900)
        light->SetEnabled(s.Flag("power"));
      else
        light->SetEnabled(true);
      if (inactive)
        light->SetEnabled(false);
    }
  }
}
void BabyDollApplication::PresentScenarioCamera() {
  if (!levelScenario)
    return;
  auto &s = *levelScenario;
  const bool radioLive = s.chapter == 1 && !s.Flag("broken:radio.target") &&
                         !paused && OnlineAudioLive();
  const auto *radio = s.Find("radio.target");
  if (radio) {
    audio.UpdateLoop("radio_static", radio->transform.position,
                     radioLive && s.Flag("radio.static") &&
                         !s.Flag("radio.broadcast"));
    audio.UpdateLoop("radio_broadcast", radio->transform.position,
                     radioLive && s.Flag("radio.broadcast"));
  }
  if (monsterObject && !s.visible)
    monsterObject->GetComponent<TransformComponent>()->SetScale(
        {.00001f, .00001f, .00001f});
  else if (monsterObject)
    monsterObject->GetComponent<TransformComponent>()->SetScale({1, 1, 1});
  if (s.cut > 0 || (s.moving && s.moveID == "radio.target")) {
    auto *item = s.Find(s.cameraID);
    if (item) {
      auto p = item->transform.position;
      auto *t = camera->GetGameObject()->GetComponent<TransformComponent>();
      Vector3 offset = s.cameraID == "ending.3" ? Vector3{0, 800, -1200}
                                                : Vector3{0, 180, -350};
      if (s.cameraID == "player.start")
        offset = Vector3::Lerp({-180, 250, 0},
                               PrototypeMath::Direction(playerStartYaw) *
                                       -config.cameraDistance +
                                   Vector3{0, 160, 0},
                               std::clamp((s.time - 7.f) / 2.f, 0.f, 1.f));
      const Vector3 aim = p + Vector3{0, 80, 0},
                    ray = offset - Vector3{0, 80, 0};
      const float length = ray.Length();
      auto *b = ScenarioBinding(s.cameraID);
      const auto ignored =
          b ? std::optional<std::size_t>{b->obstacle} : std::nullopt;
      const float distance =
          space.CameraDistance(aim, ray / length, length, 12, ignored);
      if (distance > 20) {
        const Vector3 position = aim + ray * (distance / length),
                      delta = aim - position;
        t->SetPosition(position);
        t->SetRotation(
            {std::atan2(-delta.y, std::hypot(delta.x, delta.z)) * 57.2957795f,
             std::atan2(delta.x, delta.z) * 57.2957795f, 0});
      }
    }
  }
}
