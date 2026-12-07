#pragma once
#include "ContentAuthoring.h"
#include "ObjectSoundAuthoring.h"
#include "PatrolRouteAuthoring.h"
#include "StoryIDs.h"
#include "Scene/SnapshotJson.h"
#include "TriggerAuthoringTests.h"

struct ContentAuthoringTests final : IApplication {
  TriggerAuthoringTests fixture;
  int frame = 0, genericChecks = 0;
  bool starting = false, genericPhase = false, genericReady = false,
       genericGuiDrawn = false;
  std::string switchID, cloneSwitchID, cloneDoorID, cloneListenerID;
  ObjectID switchObject, settingsObject, selectedStep;
  static void Check(bool ok, const char *text) {
    LevelScenarioTests::Check(ok, text);
  }
  World &Edit() { return *fixture.edit->GetWorld(); }
  static const ComponentFieldInfo &Field(const Component &c, const char *name) {
    auto *f = ComponentTypeRegistry::FindField(
        *ComponentTypeRegistry::Get().Find(c), name);
    if (!f)
      throw std::runtime_error(name);
    return *f;
  }
  static GameRulesComponent *Settings(World &w) {
    for (auto &o : w.GetGameObjects())
      if (auto *c = o->GetComponent<GameRulesComponent>())
        return c;
    throw std::runtime_error("missing map settings");
  }
  static GameObject *Find(World &w, const std::string &id) {
    for (auto &o : w.GetGameObjects())
      if (auto *c = o->GetComponent<PrototypePlacementComponent>();
          c && c->DesignID() == id)
        return o.get();
    return nullptr;
  }
  template <class T>
  T *Add(const char *name, Vector3 position, const std::string &id = {}) {
    Transform t;
    t.position = position;
    auto *object = Edit().CreateGameObject(name, t);
    auto c = std::make_unique<T>();
    auto *p = c.get();
    p->item.designID = id;
    object->AddComponent(std::move(c));
    return p;
  }
  bool UsesGui() const noexcept override { return true; }
  bool OnInitialize(Engine &e) override { return fixture.OnInitialize(e); }
  void OpenGenericMap() {
    World scratch;
    auto *sessionRoot =
        scratch.CreateGameObject("Reusable content session", {});
    sessionRoot->AddComponent(std::make_unique<CameraComponent>());
    sessionRoot->AddComponent(std::make_unique<ContentMapComponent>());
    auto rules = std::make_unique<GameRulesComponent>();
    rules->values["runSpeed"] = 260;
    sessionRoot->AddComponent(std::move(rules));
    auto *floor = scratch.CreateGameObject("Generic floor", {});
    floor->AddComponent(std::make_unique<GroundContentComponent>());
    Transform spawn;
    spawn.position = {0, 0, -100};
    scratch.CreateGameObject("Generic player start", spawn)
        ->AddComponent(std::make_unique<PlayerStartContentComponent>());
    auto *trigger = scratch.CreateGameObject("Generic start sequence", {});
    auto sequence = std::make_unique<TriggerContentComponent>();
    sequence->item.triggerEvent = "start";
    sequence->item.triggerActions =
        "flag|generic.started|1\nobjectiveCustom|Explore this reusable room|";
    trigger->AddComponent(std::move(sequence));
    auto area = std::make_unique<TriggerContentComponent>();
    area->item.triggerActions = "flag|generic.entered|1";
    scratch.CreateGameObject("Generic overlap area", {})
        ->AddComponent(std::move(area));
    auto captured = CaptureWorld(scratch);
    Check(captured.has_value(),
          "standalone generic map snapshot needs no original level IDs");
    rapidjson::Document d;
    d.SetObject();
    auto &allocator = d.GetAllocator();
    rapidjson::Value objects;
    Check(WriteGameObjects(captured->objects, AssetManager::Get(), allocator,
                           objects, "generic content test"),
          "serialize standalone component map");
    auto cameraID = sessionRoot->GetObjectID().ToString();
    d.AddMember("activeCamera", rapidjson::Value(cameraID.c_str(), allocator),
                allocator);
    d.AddMember("objects", objects, allocator);
    std::filesystem::path path;
    Paths::GetAbsolutePath("Intermediate/ContentAuthoring_Generic.level.json",
                           path);
    Check(WriteJsonFile(path, d, "generic content test"),
          "write disposable generic map");
    Check(fixture.session->OpenLevel(path, fixture.selection) &&
              fixture.session->StartPlay(fixture.selection),
          "editor opens and plays generic content map");
    genericPhase = true;
  }
  // Inspector action "art from prefab": an instance whose art mesh and art
  // transform were changed takes the prefab's again; "every instance" reaches
  // the others of that prefab; gameplay values stay.
  static void CheckArtFromPrefab(World &w) {
    const auto prefab = AssetManager::Get().LoadPrefab("Game/Content/Prefabs/Kit/Wall.prefab.json");
    Check(prefab != nullptr, "wall kit prefab loads");
    struct Placed {
      GameObject *root, *piece, *art;
    };
    const auto place = [&](float x) {
      Transform t;
      t.position = {x, 0, -4000};
      auto *root = InstantiatePrefab(w, *prefab, {.name = "Art reset wall", .transform = t});
      Check(root && root->GetChildren().size() == 1 && root->GetChildren().front()->GetChildren().size() == 1,
            "wall kit instance has piece and art");
      auto *piece = root->GetChildren().front();
      return Placed{root, piece, piece->GetChildren().front()};
    };
    const auto reference = place(0), a = place(500), b = place(1000);
    const auto *mesh = reference.art->GetComponent<StaticMeshComponent>()->GetStaticMesh().get();
    Check(mesh != nullptr, "wall kit art has a mesh");
    const auto artPose = reference.art->GetComponent<TransformComponent>()->GetTransform();
    for (const auto &p : {a, b}) {
      p.art->GetComponent<StaticMeshComponent>()->SetStaticMesh(nullptr);
      auto moved = artPose;
      moved.position = moved.position + Vector3{0, 0, 25};
      p.art->GetComponent<TransformComponent>()->SetTransform(moved);
      p.piece->GetComponent<PrototypePlacementComponent>()->item.halfExtents = {123, 45, 6};
    }
    const auto same = [&](const Placed &p) {
      const auto pose = p.art->GetComponent<TransformComponent>()->GetTransform();
      const Vector3 d = pose.position - artPose.position;
      return p.art->GetComponent<StaticMeshComponent>()->GetStaticMesh().get() == mesh && d.Dot(d) < 1e-6f;
    };
    auto *pa = a.piece->GetComponent<PrototypePlacementComponent>();
    Check(Field(*pa, "artFromPrefab").set(*pa, true) && same(a) && !same(b),
          "art from prefab restores this instance's mesh and art transform only");
    Check(std::abs(pa->item.halfExtents.x - 123) < .01f, "art from prefab keeps gameplay values");
    Check(Field(*pa, "artFromPrefabAll").set(*pa, true) && same(b),
          "art from prefab (every instance) restores the other instances");
    Check(!Field(*pa, "artFromPrefab").set(*pa, false), "unticked action does nothing");
    for (const auto &p : {reference, a, b})
      w.DestroyGameObject(p.root);
  }
  // Placed sound rows: the radio's Loop rows are collected from the map, and an
  // object's own event row replaces the shared JSON rule only for that object.
  static void CheckObjectSounds(BabyDollApplication &a) {
    Check(a.HasAuthoredLoop("radio_static") && a.HasAuthoredLoop("radio_broadcast"),
          "radio loop sounds come from rows placed on the radio object");
    auto &sounds = *a.objectSounds;
    const auto saved = sounds.instanceRules;
    sounds.Reset();
    (void)sounds.DrainAudioEvents();
    ObjectSoundEventComponent row;
    row.event = 0; // Open
    row.sfxID = "door_knock";
    row.volume = .5f;
    sounds.instanceRules["sound.test.a"] = {row.Rule()};
    sounds.Trigger("sound.test.a", "door", "Open", {});
    sounds.Trigger("sound.test.b", "door", "Open", {});
    sounds.Trigger("sound.test.a", "door", "Close", {});
    const auto events = sounds.DrainAudioEvents();
    Check(events.size() == 3 && events[0].sfxID == "door_knock" && std::abs(events[0].volumeScale - .5f) < .001f &&
              events[1].sfxID == "door_open" && events[2].sfxID == "door_close",
          "object sound row overrides its own event; other objects and events keep ObjectSounds.json");
    sounds.instanceRules = saved;
    sounds.Reset();
  }
  // Space/Enter during a locked cutscene ends it in one tick with the same
  // story result: later steps run, Stitch walks to the move goal, no noise.
  static void CheckCutsceneSkip(BabyDollApplication &a) {
    auto &s = *a.levelScenario;
    const auto saved = s;
    const auto brain = a.brain->Capture();
    const auto *radio = s.Find("radio.target");
    s.runs.clear(); // only the test run (no intro checkpoint side effect)
    s.runs.push_back({.source = "skip.test",
                      .lines = {"spawn|monster.1", "shot|monster.1|3|elevator",
                                "move|radio.target|8|radio", "attack|radio.target",
                                "flag|skip.done|1"}});
    PrototypeCommand watch;
    a.StepScenario(watch, 1.f / 120);
    const float before = radio ? PrototypeMath::Length(a.brain->GetPosition() - radio->transform.position) : 0;
    Check(s.cut > 0 && !s.Flag("skip.done"), "cutscene locks the view before skip");
    PrototypeCommand skip;
    skip.skip = skip.pulse = true;
    a.StepScenario(skip, 1.f / 120);
    const float after = radio ? PrototypeMath::Length(a.brain->GetPosition() - radio->transform.position) : 0;
    Check(s.cut <= 0 && !s.moving && s.Flag("skip.done") && !skip.pulse,
          "skip ends shots and moves in one tick, runs the later steps, and Space makes no noise");
    Check(radio && after < before && after < 250, "skipped move still walks Stitch to its goal");
    s = saved;
    a.brain->Restore(brain);
  }
  // The placed B1 route returns its child points in order with its own wait.
  static void CheckPatrolRoute(BabyDollApplication &a) {
    const auto route = PatrolRouteAuthoring::Find(*a.world, "b1.patrol");
    bool ordered = route && route->points.size() == 6 && std::abs(route->wait - 2.2f) < .001f;
    for (int n = 0; ordered && n < 6; ++n) {
      const auto *node = a.levelScenario->Find("L2:patrol_hall/node" + std::to_string(n));
      ordered = node && PrototypeMath::Length(node->transform.position - route->points[n]) < .01f;
    }
    Check(ordered, "placed patrol route lists its child points in order with its own wait");
    Check(!PatrolRouteAuthoring::Find(*a.world, "missing.route"), "unknown route id falls back to legacy point list");
    // 1F wander routes are placed routes too, starting on the old area markers.
    const std::vector<std::pair<std::string, std::vector<std::string>>> firstFloor{
        {"1f.hall", {"hall.route"}},
        {"1f.exhibit", {"exhibit.route", "exhibit.west", "exhibit.east"}},
        {"1f.loop", {"hall.route", "shop.route", "exhibit.route"}}};
    for (const auto &[id, markers] : firstFloor) {
      const auto placed = PatrolRouteAuthoring::Find(*a.world, id);
      bool same = placed && placed->points.size() == markers.size();
      for (std::size_t n = 0; same && n < markers.size(); ++n) {
        const auto *marker = a.levelScenario->Find(markers[n]);
        same = marker && PrototypeMath::Length(marker->transform.position - placed->points[n]) < .01f;
      }
      Check(same, ("1F placed route " + id + " starts on its area markers").c_str());
    }
    // Every patrol step names a placed route (no hand-written point lists left).
    bool allPlaced = true;
    for (const auto &item : a.contentScene->document.items)
      for (const auto &line : LevelDesign::Split(item.triggerActions, '\n'))
        if (line.rfind("patrol|", 0) == 0 && !PatrolRouteAuthoring::Find(*a.world, line.substr(7)))
          allPlaced = false, std::printf("patrol step without placed route: %s\n", line.c_str());
    Check(allPlaced, "every trigger patrol step names a placed Patrol Route");
    auto missing = StoryIDs::Missing(a.contentScene->document);
    for (const auto &id : missing)
      std::printf("missing story id %s\n", id.c_str());
    Check(missing.empty(), "map carries every design ID the story code looks up");
    auto broken = a.contentScene->document;
    std::erase_if(broken.items, [](const ContentItem &i) { return i.designID == "staff.door"; });
    missing = StoryIDs::Missing(broken);
    Check(missing.size() == 1 && missing[0] == "staff.door", "deleted story object is named by the Play check");
  }
  void OnUpdate(const InputState &, float) override {
    ++frame;
    if (starting) {
      if (!fixture.play->GetWorld()->HasBegunPlay())
        return;
      Check(PrototypeMap::active != nullptr,
            "native reusable content Play starts");
      PrototypeMap::active->Prepare();
      Check(PrototypeMap::active->IsReady(),
            "native map with attached reusable components initializes");
      auto &a = *PrototypeMap::active->GetSession();
      auto &s = *a.levelScenario;
      if (genericPhase) {
        ++genericChecks;
        Check(a.genericContentMode && !s.Find("player.start") &&
                  !s.Find("monster.1"),
              "generic content session runs without BabyDoll story IDs");
        PrototypeCommand command;
        a.StepScenario(command, 1.f / 120);
        Check(s.Flag("generic.started") &&
                  s.objective == "Explore this reusable room" &&
                  std::abs(a.config.maxSpeed - 260) < .01f,
              "standalone map executes authored start steps, objective and map "
              "rules");
        genericReady = true;
        a.player->Teleport({0, 0, 0});
        if (genericGuiDrawn && s.Flag("generic.entered")) {
          Check(true, "generic area trigger fires through engine overlap "
                      "without story IDs");
          fixture.session->StopPlay(fixture.selection);
          fixture.engine->RequestExit();
        }
        if (genericChecks > 40)
          throw std::runtime_error("generic area trigger contact timeout");
        return;
      }
      Check(std::abs(a.config.maxSpeed - 420) < .01f,
            "saved map rule overrides reach actual movement config");
      CheckObjectSounds(a);
      CheckPatrolRoute(a);
      CheckCutsceneSkip(a);
      auto tick = [&](float seconds) {
        for (int i = 0; i < int(seconds * 120) + 1; ++i) {
          PrototypeCommand c;
          a.StepScenario(c, 1.f / 120);
        }
      };
      tick(9.2f);
      {
        // The placed player doll's base pose is upright: the doll animates on
        // top of it, so a saved tilt makes the player walk tilted.
        bool upright = false;
        for (const auto &object : Edit().GetGameObjects())
          if (object->GetName() == "Voxel teddy visual") {
            const auto r = object->GetComponent<TransformComponent>()->GetTransform().rotation.ToEulerAngles();
            upright = std::abs(r.pitch) < .5f && std::abs(r.roll) < .5f;
          }
        Check(upright, "placed player doll base pose is upright (no baked animation tilt)");
      }
      auto *door = a.ScenarioBinding("test.door");
      auto *cloneDoor = a.ScenarioBinding(cloneDoorID);
      Check(door && cloneDoor && door->door->state.locked &&
                cloneDoor->door->state.locked,
            "both authored doors begin independently locked");
      auto use = [&](const std::string &id) {
        auto *b = a.ScenarioBinding(id);
        Check(b != nullptr, "arbitrary component has real gameplay binding");
        a.UseContentGameplay(1, int(b - a.contentScene->gameplay.data()));
      };
      use(switchID);
      tick(.01f);
      Check(
          s.Flag(switchID + ".started") && door->door->state.locked,
          "structured sequence sets state then waits before operating target");
      tick(.08f);
      Check(door->door->state.targetOpen && !door->door->state.locked &&
                s.Flag("test.listener.done"),
            "typed target reference unlocks and opens door then signals "
            "another trigger");
      Check(!cloneDoor->door->state.targetOpen &&
                !s.Flag(cloneListenerID + ".done"),
            "original sequence never activates cloned assembly");
      door->door->Restore({false, false, 0});
      use(cloneSwitchID);
      tick(.12f);
      Check(cloneDoor->door->state.targetOpen &&
                !door->door->state.targetOpen &&
                s.Flag(cloneListenerID + ".done"),
            "duplicated assembly retargets references and self-scoped states "
            "to cloned objects");
      use("test.generator.a");
      Check(s.mini.mode == "generator",
            "new generator works without original power/confined flags");
      Check(std::abs(s.mini.vx - .5f) < .01f,
            "per-instance ball speed reaches generator");
      for (int n = 0; n < 2; ++n) {
        s.mini.marker = s.mini.target;
        s.intents.push_back("press");
        tick(.01f);
      }
      Check(s.Flag("test.gen.a.done") && !s.Flag("test.gen.b.done") &&
                !s.Flag("elevator.power"),
            "two-success generator completes only its own flag and signal");
      use("test.generator.b");
      Check(s.mini.successes == 0 && s.mini.mode == "generator",
            "second generator starts with independent progress");
      s.intents.push_back("close");
      tick(.01f);
      auto wrong = [&](const std::string &id) {
        use(id);
        s.intents.push_back("color|B");
        tick(.01f);
        int expected = s.mini.colors[s.mini.permutation[s.mini.index]];
        s.intents.push_back(expected ? "color|B" : "color|P");
        tick(.01f);
      };
      wrong("test.wire.a");
      Check(s.deviceMisses["test.wire.a"] == 1,
            "first wiring puzzle records its own mistake");
      wrong("test.wire.b");
      Check(s.deviceMisses["test.wire.b"] == 1 &&
                s.deviceMisses["test.wire.a"] == 1,
            "second wiring puzzle does not inherit first device state");
      use("test.wire.a");
      Check(s.mini.misses == 1,
            "reopening wiring restores that device mistake count");
      s.intents.push_back("color|B");
      tick(.01f);
      int expected = s.mini.colors[s.mini.permutation[s.mini.index]];
      s.intents.push_back(expected ? "color|B" : "color|P");
      tick(.01f);
      Check(s.deviceMisses["test.wire.a"] == 0 &&
                s.deviceMisses["test.wire.b"] == 1 &&
                s.alarmSource == "test.wire.a",
            "configured two-mistake threshold emits a device-local alarm");
      use("test.wire.a");
      s.intents.push_back("color|B");
      tick(.01f);
      for (int n = 0; n < 3; ++n) {
        int color = s.mini.colors[s.mini.permutation[s.mini.index]];
        s.intents.push_back(color ? "color|P" : "color|B");
        tick(.01f);
      }
      Check(s.Flag("test.wire.a.done") && !s.Flag("belt.up"),
            "three-slot wiring completes its own outcome without original belt "
            "IDs");
      a.player->Teleport({1220, 0, -70});
      use("test.transport");
      Check(s.ride == 3,
            "generic conveyor starts from its own authored endpoints");
      tick(.6f);
      Check(s.ride == 0 && s.Flag("test.transport.done") &&
                (a.player->GetPosition() - Vector3{1220, 0, -20}).Length() <
                    .01f,
            "generic conveyor reaches own exit and completes own flag");
      LevelScenario restored = s;
      Check(restored.Decode(s.Encode()) &&
                restored.deviceMisses == s.deviceMisses &&
                restored.alarmSource == s.alarmSource,
            "per-device mistakes and alarm source survive save snapshot "
            "roundtrip");
      auto *art = a.ScenarioBinding("test.generator.a");
      auto *runtime = a.world->FindGameObject(art->root);
      Check(runtime->GetComponent<StaticMeshComponent>()->GetStaticMesh() ==
                AssetManager::Get().LoadStaticMesh(
                    "Game/Content/BabyDoll/Geometry/Box.gltf|#0"),
            "attaching gameplay preserves arbitrary authored mesh asset");
      fixture.session->StopPlay(fixture.selection);
      Check(!fixture.session->HasUnsavedChanges(),
            "reusable runtime state never leaks into saved edit map");
      OpenGenericMap();
      return;
    }
    if (frame == 2) {
      for (int count : {10, 16}) {
        LevelScenario state;
        state.mini.Start(20, count);
        LevelScenario restored;
        Check(restored.Decode(state.Encode()) &&
                  int(restored.mini.permutation.size()) == count,
              "expanded wiring slot count survives save roundtrip");
        for (int n = 0; n < count; ++n) {
          auto &m = restored.mini;
          const int result = m.Input(m.colors[m.permutation[m.index]], 20, count, 4);
          Check(result == (n == count - 1 ? 1 : 0),
                "expanded wiring accepts each slot and completes at authored count");
        }
      }
      auto *rules = Settings(Edit());
      settingsObject = rules->GetGameObject()->GetObjectID();
      Check(Field(*rules, "runSpeed").set(*rules, 420.f) &&
                !Field(*rules, "runSpeed").set(*rules, -1.f),
            "native settings field accepts valid value and rejects invalid "
            "speed");
      Check(Field(*rules, "generatorShutterBreakSeconds").set(*rules, 45.f),
            "shutter balance is editable in the saved map");
      auto *genA = Add<GeneratorPuzzleComponent>(
          "Custom generator A", {1260, 0, -60}, "test.generator.a");
      genA->item.puzzleCount = 2;
      genA->item.puzzleBallX = .5f;
      genA->item.completionFlag = "test.gen.a.done";
      genA->item.successSignal = "test.gen.a.signal";
      auto mesh = std::make_unique<StaticMeshComponent>();
      mesh->SetStaticMesh(AssetManager::Get().LoadStaticMesh(
          "Game/Content/BabyDoll/Geometry/Box.gltf|#0"));
      genA->GetGameObject()->AddComponent(std::move(mesh));
      auto *genB = Add<GeneratorPuzzleComponent>(
          "Custom generator B", {1260, 0, 20}, "test.generator.b");
      genB->item.completionFlag = "test.gen.b.done";
      genB->item.successSignal = "test.gen.b.signal";
      Check(!Field(*genA, "puzzleCount").set(*genA, 0) &&
                !Field(*genA, "puzzleTrackRadius").set(*genA, NAN),
            "per-instance puzzle fields reject unsafe settings");
      for (auto id : {"test.wire.a", "test.wire.b"}) {
        auto *c = Add<WiringPuzzleComponent>(id, {1290, 0, 20}, id);
        c->item.puzzleCount = 3;
        c->item.puzzleMistakes = std::string(id) == "test.wire.a" ? 2 : 4;
      }
      auto *transport = Add<ConveyorContentComponent>(
          "Reusable conveyor", {1220, 0, -70}, "test.transport");
      transport->item.entryPoint = {};
      transport->item.exitPoint = {0, 0, 50};
      transport->item.mechanismSeconds = .5f;
      transport->item.completionFlag = "test.transport.done";
      {
        World art;
        auto *object = art.CreateGameObject("arbitrary prop", {});
        auto visual = std::make_unique<StaticMeshComponent>();
        visual->SetStaticMesh(AssetManager::Get().LoadStaticMesh(
            "Game/Content/BabyDoll/Geometry/Box.gltf|#0"));
        object->AddComponent(std::move(visual));
        auto hiding = std::make_unique<HidingContentComponent>();
        auto *h = hiding.get();
        object->AddComponent(std::move(hiding));
        Check(object->GetComponent<PrototypeHidingAuthoringComponent>() !=
                  nullptr,
              "attaching hiding content supplies its editor helper");
        Check(
            Field(*h, "fitVisualBounds").set(*h, true),
            "artist can fit gameplay collision to existing mesh in Inspector");
        auto half = h->item.halfExtents;
        object->GetComponent<PrototypeHidingAuthoringComponent>()
            ->CreateMarkers(true);
        Check(ContentAuthoring::FitVisualBounds(*h, true) &&
                  (h->item.halfExtents - half).Length() < .01f,
              "fitting art excludes edit-only position markers");
      }
      auto *door = Add<DoorContentComponent>("Reusable door", {1230, 60, -220},
                                             "test.door");
      door->item.requiredKeyID = 999;
      door->item.halfExtents = {8, 60, 30};
      auto *listener = Add<TriggerContentComponent>(
          "Device completion sequence", {0, 0, 0}, "test.listener");
      listener->item.triggerEvent = "signal";
      listener->item.triggerTarget = "$self";
      listener->item.triggerActions = "flag|$self.done|1";
      auto *sw = Add<SwitchContentComponent>("Reusable switch", {1240, 0, 60});
      switchObject = sw->GetGameObject()->GetObjectID();
      switchID = sw->DesignID();
      sw->item.triggerActions = "flag|$self.started|1\nwait|0.05\ndoor|test."
                                "door|unlock\ndoor|test.door|open";
      Check(Field(*sw, "addActionStep").set(*sw, true),
            "native action-step checkbox imports existing code and appends a "
            "step");
      CheckArtFromPrefab(Edit());
      auto steps = ContentAuthoring::Steps(sw->GetGameObject());
      Check(steps.size() == 5 &&
                sw->Export().triggerActions.find(
                    "flag|" + switchID + ".started|1") != std::string::npos,
            "converting existing trigger code preserves its sequence and self "
            "references");
      for (int n : {2, 3})
        Check(
            Field(*steps[n], "targetObject")
                .set(*const_cast<TriggerActionComponent *>(steps[n]),
                     ComponentReference{door->GetGameObject()->GetObjectID(),
                                        typeid(PrototypePlacementComponent)}),
            "native component target selector connects derived door component");
      auto *signal = const_cast<TriggerActionComponent *>(steps.back());
      Check(Field(*signal, "action").set(*signal, 6),
            "native action dropdown selects signal operation");
      signal->SetTargetReference(listener);
      selectedStep = signal->GetGameObject()->GetObjectID();
      auto captured = CaptureWorld(Edit());
      Check(captured.has_value(),
            "typed components and target references can be captured");
      auto copied = CopyGameObjects(
          *captured, {door->GetGameObject()->GetObjectID(), switchObject,
                      listener->GetGameObject()->GetObjectID()});
      Check(copied.has_value(),
            "native hierarchy copies reusable linked assembly");
      std::unordered_map<ObjectID, ObjectID> ids;
      for (const auto &o : copied->objects)
        ids[o.objectID] = ObjectID::Generate();
      ReplaceObjectIDs(copied->objects, ids);
      std::vector<GameObject *> clones;
      Check(RestoreGameObjects(copied->objects, Edit(),
                               SnapshotReferenceScope::RestoredObjects, clones),
            "native clone remaps typed component references");
      auto *cloneSwitch = Edit()
                              .FindGameObject(ids[switchObject])
                              ->GetComponent<SwitchContentComponent>();
      cloneSwitchID = cloneSwitch->DesignID();
      cloneDoorID =
          Edit()
              .FindGameObject(ids[door->GetGameObject()->GetObjectID()])
              ->GetComponent<DoorContentComponent>()
              ->DesignID();
      cloneListenerID =
          Edit()
              .FindGameObject(ids[listener->GetGameObject()->GetObjectID()])
              ->GetComponent<TriggerContentComponent>()
              ->DesignID();
      Check(cloneSwitchID != switchID && cloneDoorID != "test.door" &&
                cloneListenerID != "test.listener",
            "cloning generates distinct stable content IDs");
      Check(cloneSwitch->Export().triggerActions.find(
                "door|" + cloneDoorID + "|open") != std::string::npos,
            "cloned action resolves cloned target rather than original ID");
      fixture.session->NotifyWorldModified(Edit());
      fixture.session->RecordUndoState();
      Check(fixture.session->Undo(fixture.selection) &&
                !Find(Edit(), switchID) &&
                std::abs(Settings(Edit())->values["runSpeed"] - 400) < .01f,
            "Undo restores settings and removes assembled components");
      Check(fixture.session->Redo(fixture.selection) && Find(Edit(), switchID),
            "Redo restores typed assembly and references");
      Check(fixture.session->SaveLevel(),
            "save edited rules, modules and ordered steps");
      auto path = fixture.session->GetLevelPath();
      Check(fixture.session->OpenLevel(path, fixture.selection),
            "reload authored content map");
      Check(std::abs(Settings(Edit())->values["runSpeed"] - 420) < .01f &&
                Find(Edit(), switchID)
                        ->GetComponent<PrototypePlacementComponent>()
                        ->Export()
                        .triggerActions.find(cloneDoorID) == std::string::npos,
            "reload preserves values and original versus clone references");
      fixture.selection.Select(Settings(Edit())->GetGameObject());
    }
    if (frame == 4)
      fixture.selection.Select(Edit().FindGameObject(selectedStep));
    if (frame == 6) {
      Check(fixture.session->StartPlay(fixture.selection),
            "native Play clones authored component graph");
      starting = true;
    }
  }
  void OnGui() override {
    if (genericReady && PrototypeMap::active &&
        PrototypeMap::active->IsReady()) {
      auto &a = *PrototypeMap::active->GetSession();
      auto before = a.levelScenario->Encode();
      a.DrawScenario();
      LevelScenarioGuideTests::Dump("ContentAuthoring_Generic",
                                    {ImGui::GetForegroundDrawList()});
      Check(before == a.levelScenario->Encode(),
            "generic HUD renders authored objective without mutating gameplay");
      genericGuiDrawn = true;
      return;
    }
    if (starting)
      return;
    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({740, 690}, ImGuiCond_Always);
    fixture.inspector.Draw(fixture.selection);
    if (frame == 3 || frame == 4) {
      ImGui::Begin("Inspector");
      LevelScenarioGuideTests::Dump(frame == 3 ? "ContentAuthoring_Settings" : "ContentAuthoring_Steps",
                                    {ImGui::GetWindowDrawList()});
      ImGui::End();
    }
  }
  void OnShutdown() noexcept override { fixture.OnShutdown(); }
};
