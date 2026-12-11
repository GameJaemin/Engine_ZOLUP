#include "ContentKitTests.h"
#include "HidingAuthoring.h"
#include "TriggerAuthoring.h"
#include "TraversalComponent.h"
#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>
#include "Engine.h"
#include "Component/CameraComponent.h"

auto ContentKitTests::TeleportToView() -> void {
    auto &a = *PrototypeMap::active->GetSession();
    const auto &v = views[view];
    if (v[1] < -500 && a.levelScenario) { // B1: chapter 2, as the B1 review shots
      a.levelScenario->chapter = 2;
      a.levelScenario->flags["power"] = viewPower;
      a.RefreshScenarioVisuals();
    }
    a.TeleportForTest({v[0], v[1], v[2]});
    a.player->SetYaw(v[3]);
    a.orbit->Reset(Vector3{v[0], v[1], v[2]} + Vector3{0, a.config.cameraAimHeight, 0}, v[3], a.config);
    a.paused = false;
  }

ContentKitTests::ContentKitTests(bool exportMode, bool overviewMode ) : exporting(exportMode), overview(overviewMode) {}

auto ContentKitTests::Check(bool ok, const char *text) -> void {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text);
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(text);
  }

auto ContentKitTests::OnInitialize(Engine &e) -> bool {
    engine = &e;
    PrototypeMap::host = &e;
    edit = &e.CreateWorldContext();
    play = &e.CreateWorldContext();
    editor = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
    auto hidden = std::make_unique<EditorViewport>(selection, visibility, 0);
    hidden->SetWorldContext(play);
    e.AddViewport(std::move(hidden));
    if (!pumpTarget.Initialize(L"ContentKit.Target", 1, 1))
      throw std::runtime_error("render target");
    auto viewport = std::make_unique<PrototypeMapViewport>();
    viewport->SetRenderTarget(&pumpTarget);
    e.AddViewport(std::move(viewport));
    if (exporting) {
      if (variantsOnly)
        ExportVariants();
      else
        Export();
      e.RequestExit();
      return true;
    }
    if (overview) {
      Check(Paths::GetAbsolutePath(playMap.empty() ? "Game/Content/Maps/Map_Overview.level.json" : playMap, mapPath) &&
                editor->OpenLevel(mapPath, selection),
            "editor opens Map_Overview");
      Check(editor->StartPlay(selection), "Map_Overview starts Play");
      return true;
    }
    BuildMap();
    return true;
  }

auto ContentKitTests::WalkOverview() -> void {
    auto &a = *PrototypeMap::active->GetSession();
    const auto before = a.player->GetPosition();
    if (playMap.empty())
      Check(std::abs(before.x) < 1 && std::abs(before.z - 1350) < 1, "player starts at the placed Player");
    std::printf("  start (%.1f, %.1f, %.1f) mode %d cut %.2f\n", before.x, before.y, before.z,
                int(a.player->GetMode()), a.levelScenario ? a.levelScenario->cut : -1.f);
    for (int frame = 0; frame < 480; ++frame) {
      PrototypeCommand command;
      command.forward = 1;
      if (frame % 24 == 0)
        command.feet.push_back(a.player->GetLastFoot() == 0 ? 1 : 0);
      a.Simulate(command, 1.f / 120);
    }
    const auto after = a.player->GetPosition();
    std::printf("  end (%.1f, %.1f, %.1f) mode %d free %d\n", after.x, after.y, after.z,
                int(a.player->GetMode()),
                int(a.space.IsFree(after, a.config.playerRadius, a.config.playerHeight)));
    if (!playMap.empty())
      CrawlEveryPassage();
    Check(PrototypeMath::Length(after - before) > 50, "player walks in Map_Overview");
    editor->StopPlay(selection);
    engine->RequestExit();
  }

auto ContentKitTests::CrawlEveryPassage() -> void {
    auto &a = *PrototypeMap::active->GetSession();
    const auto savedNetwork = a.traversal->CaptureNetwork();
    const auto savedPosition = a.player->GetPosition();
    const auto savedMode = a.player->GetMode();
    const auto &links = a.traversal->links;
    int passages = 0, stuck = 0;
    for (std::size_t index = 0; index < links.size(); ++index) {
      const TraversalLink link = links[index];
      if (link.kind != TraversalKind::Crawl)
        continue;
      ++passages;
      std::string name = "#" + std::to_string(index);
      if (a.contentScene)
        for (const auto &binding : a.contentScene->gameplay)
          if (binding.traversal == int(index))
            name = binding.item.name + " (" + binding.item.id + ")";
      Vector3 axis = link.end - link.start;
      axis.y = 0;
      const float length = axis.Length();
      if (length <= 1) {
        std::printf("[FAIL] passage has two mouths: %s\n", name.c_str());
        ++stuck;
        continue;
      }
      axis = axis / length;
      for (bool fromEnd : {false, true}) {
        a.traversal->ApplyNetwork({});
        a.player->SetMode(PlayerMode::Moving);
        const Vector3 mouth = fromEnd ? link.end : link.start;
        const Vector3 farMouth = fromEnd ? link.start : link.end;
        a.player->Teleport(mouth + axis * ((fromEnd ? 1.f : -1.f) * a.config.playerRadius));
        const bool begun = a.traversal->Begin(int(index), *a.player, a.config, &a.space);
        float time = 0;
        while (begun && a.traversal->IsActive() && time < 60.f) {
          a.traversal->Step({}, 1.f / 60, a.config, a.space, *a.player);
          time += 1.f / 60;
        }
        const bool left = begun && !a.traversal->IsActive();
        const bool out = left && !a.traversal->TurnedBack();
        const auto p = a.player->GetPosition();
        std::printf("  [crawl] %s from %s: %s at (%.1f, %.1f, %.1f), %.0f cm from far mouth, %.1f s; "
                    "start (%.1f, %.1f, %.1f) end (%.1f, %.1f, %.1f)\n",
                    name.c_str(), fromEnd ? "end" : "start",
                    !begun ? "CANNOT ENTER" : out ? "out" : left ? "TURNED BACK" : "STUCK", p.x, p.y, p.z,
                    PrototypeMath::Length(p - farMouth), time, link.start.x, link.start.y, link.start.z,
                    link.end.x, link.end.y, link.end.z);
        if (!out) {
          // Name what holds the player: every enabled obstacle touching a body around the stop point.
          const float reach = a.config.playerRadius + 40.f;
          for (std::size_t o = 0; o < a.space.obstacles.size(); ++o) {
            const auto &ob = a.space.obstacles[o];
            if (!ob.enabled || ob.groundOnly)
              continue;
            if (ob.maximum.x < p.x - reach || ob.minimum.x > p.x + reach || ob.maximum.z < p.z - reach ||
                ob.minimum.z > p.z + reach || ob.maximum.y < p.y || ob.minimum.y > p.y + a.config.playerHeight)
              continue;
            std::printf("    obstacle %zu min (%.1f, %.1f, %.1f) max (%.1f, %.1f, %.1f) passHeight %.1f\n", o,
                        ob.minimum.x, ob.minimum.y, ob.minimum.z, ob.maximum.x, ob.maximum.y, ob.maximum.z,
                        ob.passHeight);
          }
        }
        // Report every passage before failing, so one run lists all of them.
        std::printf("[%s] crawl through %s from its %s\n", out ? "PASS" : "FAIL", name.c_str(), fromEnd ? "end" : "start");
        if (!out)
          ++stuck;
      }
    }
    std::printf("  [crawl] %d passages\n", passages);
    Check(stuck == 0, "every passage can be crawled through from both mouths");
    a.traversal->ApplyNetwork(savedNetwork);
    a.player->Teleport(savedPosition);
    a.player->SetMode(savedMode);
  }

auto ContentKitTests::CrawlCapture() -> void {
    auto &a = *PrototypeMap::active->GetSession();
    auto &t = *a.traversal;
    // A background test window never has focus: a captured mouse would pause the
    // game on every frame. Leave it released and keep the game running.
    if (a.captured)
      a.SetCaptured(false);
    a.paused = false;
    Check(crawlCapture < int(t.links.size()) && t.links[crawlCapture].kind == TraversalKind::Crawl, "--crawl-capture names a crawl passage");
    const auto &L = t.links[crawlCapture];
    const Vector3 from = crawlReverse ? L.end : L.start;
    Vector3 dir = (crawlReverse ? L.start : L.end) - from;
    dir.y = 0;
    dir = dir / (std::max)(dir.Length(), .001f);
    if (++crawlFrame < 0)
      return;
    if (crawlFrame == 0) { // stand a step before the mouth, facing along the passage
      const float yaw = std::atan2(dir.x, dir.z) * 57.29578f;
      a.TeleportForTest(from - dir * 40);
      a.player->SetYaw(yaw);
      a.orbit->Reset(a.player->GetPosition() + Vector3{0, a.config.cameraAimHeight, 0}, yaw, a.config);
    }
    // Without focus the editor feeds the game no input and does not advance it:
    // drive it here exactly like a player (interact once the passage is offered).
    PrototypeCommand command;
    if (crawlFrame >= 60 && !crawlBegan)
      command.interact = a.SelectInteraction().kind == BabyDollApplication::InteractionKind::Traversal;
    a.Simulate(command, 1.f / 60);
    (void)a.world->GetPhysicsScene().Update(1.f / 60);
    a.Present(1.f / 60);
    { // the editor's runner view follows the game camera only while focused
      auto *runner = PrototypeMap::active->GetGameObject();
      if (runner->GetParent()) (void)runner->SetParent(nullptr);
      runner->GetComponent<TransformComponent>()->SetTransform(a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform());
      if (auto *view = runner->GetComponent<CameraComponent>()) {
        (void)view->SetVerticalFovDegrees(a.camera->GetVerticalFovDegrees());
        (void)view->SetClipDistances(5, 10000);
      }
    }
    crawlBegan = crawlBegan || t.IsActive();
    if (crawlBegan && !t.IsActive())
      ++crawlAfter;
    const auto texture = PrototypeMap::active->GetRenderTarget().FindTextureID();
    for (const auto &result : Hakko::DataHub::ReadbackResultList) {
      if (crawlPending <= 0 || result.texId != texture || result.width != 1280)
        continue;
      --crawlPending;
      std::filesystem::path out;
      Check(Paths::GetAbsolutePath("Intermediate/Crawl_" + std::to_string(crawlShots) + ".rgba", out), "crawl capture path");
      std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char *>(result.rawData.data()), result.rawData.size());
      const auto cam = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform().position;
      const auto p = a.player->GetPosition();
      std::printf("CRAWLSHOT %d frame %d phase %s cam (%.0f %.0f %.0f) doll (%.0f %.0f %.0f)\n", crawlShots, crawlFrame,
                  !crawlBegan ? "approach" : t.IsActive() ? "crawl" : "out", cam.x, cam.y, cam.z, p.x, p.y, p.z);
      std::fflush(stdout);
      ++crawlShots;
      break;
    }
    if (crawlFrame >= 50 && crawlFrame % 8 == 0 && crawlAfter < 150) {
      Hakko::DataHub::RTB_ReadbackTexture request{};
      request.texId = texture;
      Hakko::DataHub::SendRTB(request);
      ++crawlPending;
    }
    if (crawlAfter >= 160 || crawlFrame > 4000) {
      Check(crawlBegan, "the crawl began from the mouth");
      crawlFrame = 100000;
      editor->StopPlay(selection);
      engine->RequestExit();
    }
  }

auto ContentKitTests::CaptureView() -> void {
    if (hideCamera) {
      InputState held; // hiding lasts while the use key (T) is held
      held.PressKey(Key::T);
      auto &a = *PrototypeMap::active->GetSession();
      a.paused = false; // a background test window loses focus and would pause
      if (!a.captured)
        a.SetCaptured(true);
      PrototypeMap::active->RouteInput(held, false);
    }
    if (!views.empty() && captureFrame == 0)
      TeleportToView();
    const auto texture = PrototypeMap::active->GetRenderTarget().FindTextureID();
    if (captureFrame == 19) {
      auto &a = *PrototypeMap::active->GetSession();
      const auto pos = [](GameObject *o) { return o->GetComponent<TransformComponent>()->GetWorldTransform().position; };
      const auto c = pos(a.camera->GetGameObject()), v = pos(PrototypeMap::active->GetGameObject()),
                 p = a.player->GetPosition(), d = pos(a.playerVisual);
      std::printf("  camera (%.0f %.0f %.0f) view (%.0f %.0f %.0f) player (%.0f %.0f %.0f) teddy (%.0f %.0f %.0f) paused %d mode %d\n",
                  c.x, c.y, c.z, v.x, v.y, v.z, p.x, p.y, p.z, d.x, d.y, d.z, int(a.paused), int(a.player->GetMode()));    }
    if (++captureFrame == 20) {
      Hakko::DataHub::RTB_ReadbackTexture request{};
      request.texId = texture;
      Hakko::DataHub::SendRTB(request);
    }
    if (captureFrame > 300)
      throw std::runtime_error("game view readback timed out");
    for (const auto &result : Hakko::DataHub::ReadbackResultList) {
      if (captureFrame <= 20 || result.texId != texture)
        continue;
      double sum = 0;
      for (std::size_t i = 0; i < result.rawData.size(); i += 4)
        sum += 0.2126 * unsigned(result.rawData[i]) + 0.7152 * unsigned(result.rawData[i + 1]) + 0.0722 * unsigned(result.rawData[i + 2]);
      const double mean = sum / (result.rawData.size() / 4.0);
      std::printf("  game view %ux%u mean luminance %.1f\n", result.width, result.height, mean);
      std::filesystem::path out;
      Check(Paths::GetAbsolutePath(views.empty() ? std::string("Intermediate/PlayMapView.rgba")
                                                  : "Intermediate/PlayMapView_" + std::to_string(view) + ".rgba",
                                   out),
            "view output path");
      std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char *>(result.rawData.data()), result.rawData.size());
      Check(result.width == 1280 && result.height == 720, "game view renders at 1280 x 720");
      captureFrame = 1000;
      Check(mean > 4, "game view is not blank");
      break; // stopping Play below releases render targets: leave the list first
    }
    if (captureFrame != 1000)
      return;
    if (!views.empty()) {
      if (++view < views.size()) {
        StandAtView();
        return;
      }
      editor->StopPlay(selection);
      engine->RequestExit();
      return;
    }
    if (hideCamera) {
      auto &a = *PrototypeMap::active->GetSession();
      Check(a.player->GetMode() == PlayerMode::Hidden, "player is hidden in the hiding spot");
      editor->StopPlay(selection);
      engine->RequestExit();
      return;
    }
    WalkOverview();
  }

auto ContentKitTests::SavePrefab(World &world, GameObject &root, const std::string &name, std::string relative ) -> void {
    if (relative.empty())
      relative = std::string(Folder) + name + ".prefab.json";
    auto snapshot = CaptureWorld(world);
    Check(snapshot.has_value(), "capture map for prefab export");
    auto prefab = CreatePrefabFromSubtree(*snapshot, root.GetObjectID(), relative, AssetManager::Get());
    std::filesystem::path path;
    Check(prefab && Paths::GetAbsolutePath(relative, path) && SavePrefabFile(path, prefab->prefab, AssetManager::Get()),
          ("export prefab " + name).c_str());
  }

auto ContentKitTests::AtOrigin(GameObject &root) -> void {
    auto *t = root.GetComponent<TransformComponent>();
    auto value = t->GetTransform();
    value.position = {};
    t->SetTransform(value);
  }

auto ContentKitTests::Child(World &world, GameObject *parent, const std::string &name, Vector3 position ) -> GameObject * {
    Transform t;
    t.position = position;
    auto *o = world.CreateGameObject(name, t);
    if (parent)
      Check(o->SetParent(parent), "parent kit object");
    return o;
  }

auto ContentKitTests::Box(World &world, GameObject *parent, const std::string &name, Vector3 scale) -> GameObject * {
    auto *o = Child(world, parent, name);
    auto t = o->GetComponent<TransformComponent>()->GetTransform();
    t.scale = scale;
    o->GetComponent<TransformComponent>()->SetTransform(t);
    auto *mesh = static_cast<StaticMeshComponent *>(o->AddComponent(std::make_unique<StaticMeshComponent>()));
    const auto model = AssetManager::Get().LoadModel("Game/Content/BabyDoll/Geometry/Box.gltf");
    Check(model && !model->meshes.empty(), "kit box mesh");
    mesh->SetStaticMesh(model->meshes.front());
    return o;
  }

auto ContentKitTests::Export() -> void {
    std::filesystem::path map;
    Check(Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json", map) && editor->OpenLevel(map, selection),
          "open Map_Prototype for export");
    World &w = *edit->GetWorld();
    std::filesystem::path folder;
    Paths::GetAbsolutePath(Folder, folder);
    std::filesystem::create_directories(folder);

    // 1. Game actors + map runner + rules in one prefab.
    auto *game = w.CreateGameObject("BabyDoll Game", {});
    // The runner draws the game view through a camera on its own object, and
    // follows the game camera in Play, so it is a child, not the group root.
    auto *view = Child(w, game, "Game view");
    auto *runner = static_cast<ContentMapComponent *>(view->AddComponent(std::make_unique<ContentMapComponent>()));
    Check(runner->SetWidth(1280) && runner->SetHeight(720), "game view resolution");
    auto *viewCamera = static_cast<CameraComponent *>(view->AddComponent(std::make_unique<CameraComponent>()));
    (void)viewCamera->SetClipDistances(5, 10000);
    auto rules = std::make_unique<GameRulesComponent>();
    if (auto *authored = First<GameRulesComponent>(w))
      for (auto &[key, value] : rules->values)
        if (auto it = authored->GetComponent<GameRulesComponent>()->values.find(key);
            it != authored->GetComponent<GameRulesComponent>()->values.end())
          value = it->second;
    game->AddComponent(std::move(rules));
    // The player character is its own prefab: drop it in the map to play it.
    GameObject *player = GameRig::Find(w, "player");
    Check(player && !player->GetParent(), "map has a placed player character");
    std::vector<GameObject *> rigs;
    for (const auto &o : w.GetGameObjects())
      // The map's own lighting (role "ambient") stays in the map: placing the
      // game prefab must not change a map's lights.
      if (o.get() != game && o.get() != player && o->GetComponent<GameRigComponent>() && !o->GetParent()
          && o->GetComponent<GameRigComponent>()->role != "ambient")
        rigs.push_back(o.get());
    for (auto *rig : rigs)
      Check(rig->SetParent(game), "group actor under BabyDoll Game");
    Check(rigs.size() >= 8, "all game actors except the player are in the game prefab");
    SavePrefab(w, *game, "BabyDoll Game");
    {
      auto *t = player->GetComponent<TransformComponent>();
      auto pose = t->GetTransform();
      pose.position = {};
      pose.rotation = {};
      t->SetTransform(pose);
      player->SetName("Player");
      // The character brings its third-person camera (Inspector-editable).
      if (!player->GetComponent<ThirdPersonCameraComponent>())
        player->AddComponent(std::make_unique<ThirdPersonCameraComponent>());
      SavePrefab(w, *player, "Player", PlayerPrefab);
    }

    // 2. Features taken from the authored map (function + art + anchors).
    // Kit pieces that Map_Prototype already places as instances are the
    // source now: exporting them again would give their objects new IDs and
    // drop every override the map keeps on them (door locks, hiding points).
    std::string mapText;
    {
      std::ifstream in(map, std::ios::binary);
      mapText.assign(std::istreambuf_iterator<char>(in), {});
    }
    const auto feature = [&](GameObject *o, const std::string &name) {
      if (mapText.find("\"prefab\": \"" + std::string(Folder) + name + ".prefab.json\"") != std::string::npos) {
        std::printf("[KEEP] %s: Map_Prototype places it as instances; not exported again\n", name.c_str());
        return;
      }
      Check(o != nullptr, ("map has a " + name).c_str());
      AtOrigin(*o);
      o->SetName(name);
      // A kit piece must work in any map: drop links to Map_Prototype rooms,
      // shutters and story stages (Play refuses links to missing objects).
      if (auto *placement = o->GetComponent<PrototypePlacementComponent>()) {
        auto &item = placement->item;
        item.ownerRoom.clear();
        item.monitoredShutter.clear();
        placement->ownerRoomObject = {};
        placement->monitoredShutterObject = {};
        item.activationCondition.clear();
        if (item.triggerTarget != "$self")
          item.triggerTarget.clear();
        if (item.triggerActions.starts_with("stage|"))
          item.triggerActions.clear();
        // Puzzles: no story ID or story flags (elevator.power, belt.up). Each
        // placed copy completes and signals under its own ID.
        const bool wiring = o->GetComponent<WiringPuzzleComponent>() != nullptr;
        if (wiring || o->GetComponent<GeneratorPuzzleComponent>()) {
          item.designID.clear();
          item.completionFlag = "$self.done";
          item.successSignal = "$self.done";
          item.failureSignal = wiring ? "$self.alarm" : "";
        }
      }
      // The editor drops a prefab with its root at the origin. A piece pivots at
      // the centre of its box, so the root is a plain floor-level point and the
      // piece sits half its box height above it (Play lifts it out of the root).
      if (name == "Floor") {
        SavePrefab(w, *o, name);
        return;
      }
      auto *placement = o->GetComponent<PrototypePlacementComponent>();
      Check(placement != nullptr, ("kit piece has a placement: " + name).c_str());
      auto *t = o->GetComponent<TransformComponent>();
      auto pose = t->GetTransform();
      pose.position = {0, placement->item.halfExtents.y, 0};
      t->SetTransform(pose);
      o->SetName(name + " · 기능");
      auto *root = Child(w, nullptr, name);
      Check(o->SetParent(root), ("stand " + name + " on a floor-level root").c_str());
      SavePrefab(w, *root, name);
    };
    feature(First<DoorContentComponent>(w), "Door");
    feature(First<HidingContentComponent>(w), "Hiding Spot");
    feature(First<LureContentComponent>(w), "Lure");
    feature(First<GlassContentComponent>(w), "Glass Tile");
    feature(First<PickupContentComponent>(w), "Pickup");
    feature(First<PassageContentComponent>(w), "Crawl Passage");
    feature(First<ShutterContentComponent>(w), "Shutter");
    feature(First<GeneratorPuzzleComponent>(w), "Generator Puzzle");
    feature(First<WiringPuzzleComponent>(w), "Wiring Puzzle");
    feature(First<CollisionContentComponent>(w), "Wall");
    feature(First<GroundContentComponent>(w), "Floor");

    // A post-height switch: press it to run its steps (first a subtitle).
    {
      auto *root = Child(w, nullptr, "Switch");
      auto *piece = Child(w, root, "Switch · 기능", {0, 55, 0});
      auto lever = std::make_unique<SwitchContentComponent>();
      lever->item.halfExtents = {15, 55, 15};
      lever->item.collision = true;
      lever->item.interactionRadius = 150;
      lever->useStructuredSteps = true;
      piece->AddComponent(std::move(lever));
      Box(w, piece, "Art readable blockout (replaceable)", {.3f, 1.1f, .3f});
      auto say = std::make_unique<TriggerActionComponent>();
      say->action = 10; // 자막
      say->text = "스위치를 눌렀습니다";
      Child(w, piece, "트리거 실행 단계")->AddComponent(std::move(say));
      SavePrefab(w, *root, "Switch");
    }
    // Pieces built from one content component and a box of art (2 * half / 100):
    // the root is a floor-level point, the piece stands `lift` above it.
    const auto kit = [&](const std::string &name, std::unique_ptr<PrototypePlacementComponent> component, Vector3 half,
                         bool art, float lift) {
      auto *root = Child(w, nullptr, name);
      auto *piece = Child(w, root, name + " · 기능", {0, lift, 0});
      component->item.halfExtents = half;
      auto *placed = static_cast<PrototypePlacementComponent *>(piece->AddComponent(std::move(component)));
      if (art)
        Box(w, piece, "Art readable blockout (replaceable)", half * (1.f / 50));
      return std::pair{root, placed};
    };
    {
      // Furniture, pillars, crates: a box that blocks player and Stitch.
      auto [root, block] = kit("Block", std::make_unique<CollisionContentComponent>(), {50, 50, 50}, true, 50);
      SavePrefab(w, *root, "Block");
    }
    {
      // Breaks (and makes a noise) when the player walks into it, then lets them pass.
      auto [root, pot] = kit("Breakable", std::make_unique<BreakableContentComponent>(), {20, 25, 20}, true, 25);
      pot->item.interactionRadius = 55;
      // Its break sound as an editable row (same values as the
      // Config/ObjectSounds.json default), so a variant can make it louder.
      auto row = std::make_unique<ObjectSoundEventComponent>();
      row->event = 2; // Break
      row->sfxID = "pot_break";
      row->radius = 1100;
      row->cooldown = 1;
      row->reaction = 0; // Suspicious
      Child(w, pot->GetGameObject(), "소리 줄 (Break · 스티치가 듣는 소리)")->AddComponent(std::move(row));
      SavePrefab(w, *root, "Breakable");
    }
    {
      // Makes a noise each time the player bumps into it.
      auto [root, toy] = kit("Noise Prop", std::make_unique<NoisePropContentComponent>(), {15, 10, 15}, true, 10);
      toy->item.interactionRadius = 55;
      SavePrefab(w, *root, "Noise Prop");
    }
    {
      // A sign the player reads: its text is the 표지판 문구 field (triggerActions).
      auto [root, sign] = kit("Sign", std::make_unique<ReadableContentComponent>(), {35, 45, 5}, true, 45);
      sign->item.collision = true;
      sign->item.interactionRadius = 150;
      sign->item.triggerActions = "여기에 안내 문구를 입력하세요";
      SavePrefab(w, *root, "Sign");
    }
    {
      // Walk in to save; respawn on the floor at the root. The box reaches a
      // little below the floor so a player standing on it is always inside.
      auto [root, save] = kit("Checkpoint", std::make_unique<CheckpointContentComponent>(), {100, 100, 100}, false, 80);
      save->item.respawnOffset = {0, -80, 0};
      SavePrefab(w, *root, "Checkpoint");
    }
    {
      // A room volume: shutters and conditions (playerInside:, monsterInside:) refer to it.
      auto [root, room] = kit("Room", std::make_unique<AreaContentComponent>(), {300, 150, 300}, false, 150);
      SavePrefab(w, *root, "Room");
    }
    {
      // Controls the shutter linked in 감시 셔터 (open / close).
      auto [root, panel] = kit("Security Panel", std::make_unique<SecurityPanelContentComponent>(), {40, 60, 20}, true, 60);
      panel->item.collision = true;
      panel->item.interactionRadius = 150;
      SavePrefab(w, *root, "Security Panel");
    }
    {
      // Use it at the near end: the player rides from the boarding point to the
      // drop-off point past the far end, then 완료 상태 is set.
      auto [root, belt] = kit("Conveyor", std::make_unique<ConveyorContentComponent>(), {50, 10, 200}, true, 10);
      belt->item.entryPoint = {0, -10, -240};
      belt->item.exitPoint = {0, -10, 240};
      belt->item.mechanismSeconds = 4;
      belt->item.interactionRadius = 150;
      belt->item.completionFlag = "$self.done";
      SavePrefab(w, *root, "Conveyor");
    }

    // 3. Small templates built from components.
    auto *start = Child(w, nullptr, "Player Start");
    {
      auto startData = std::make_unique<PlayerStartContentComponent>();
      startData->item.visualAsset = "Game/Content/Characters/Doll/Doll.gltf"; // default player character
      start->AddComponent(std::move(startData));
    }
    SavePrefab(w, *start, "Player Start");
    auto *enemy = Child(w, nullptr, "Enemy Start");
    enemy->AddComponent(std::make_unique<EnemyStartContentComponent>());
    SavePrefab(w, *enemy, "Enemy Start");
    auto *marker = Child(w, nullptr, "Marker");
    marker->AddComponent(std::make_unique<MarkerContentComponent>());
    SavePrefab(w, *marker, "Marker");

    auto *trigger = Child(w, nullptr, "Trigger");
    auto area = std::make_unique<TriggerContentComponent>();
    area->item.triggerEvent = "enter";
    area->item.halfExtents = {150, 150, 150};
    area->useStructuredSteps = true;
    trigger->AddComponent(std::move(area));
    auto step = std::make_unique<TriggerActionComponent>();
    step->action = 10; // 자막
    step->text = "트리거에 들어왔습니다";
    Child(w, trigger, "트리거 실행 단계")->AddComponent(std::move(step));
    SavePrefab(w, *trigger, "Trigger");

    auto *route = Child(w, nullptr, "Patrol Route");
    route->AddComponent(std::make_unique<PatrolRouteComponent>());
    for (int n = 0; n < 3; ++n)
      Child(w, route, "Point " + std::to_string(n), {n == 1 ? 600.f : 0.f, 0, n == 2 ? 600.f : 0.f});
    // Each point carries its editor pin (hidden in Play) so it shows in the viewport.
    Check(PatrolRouteAuthoring::RefreshMarkers() >= 3, "patrol points get their pins");
    SavePrefab(w, *route, "Patrol Route");

    // Game sound: a sound row (ObjectSoundEventComponent) plays only as a child
    // of a placed content object, so the loop hangs under a marker point.
    auto *speaker = Child(w, nullptr, "Sound Loop");
    speaker->AddComponent(std::make_unique<MarkerContentComponent>());
    auto loop = std::make_unique<ObjectSoundEventComponent>();
    loop->event = 7; // Loop
    loop->sfxID = "room_tone";
    loop->reaction = 2;
    loop->radius = 0;
    Child(w, speaker, "소리 줄 (Loop · 조건 동안 반복)")->AddComponent(std::move(loop));
    SavePrefab(w, *speaker, "Sound Loop");
    // Ambient sound: a WAV played in 3D around a point; Stitch never hears it.
    auto *ambient = Child(w, nullptr, "Ambient Sound");
    auto air = std::make_unique<SoundEmitterContentComponent>();
    air->item.asset = "Game/Content/BabyDoll/Audio/Horror/exhibition_air.wav";
    air->item.volume = .4f;
    air->item.minDistance = 100;
    air->item.maxDistance = 1200;
    ambient->AddComponent(std::move(air));
    SavePrefab(w, *ambient, "Ambient Sound");
    std::printf("[PASS] content kit exported to %s\n", Folder);
  }

auto ContentKitTests::Feature(GameObject *root) -> PrototypePlacementComponent & {
    auto *piece = Piece(root);
    Check(piece != nullptr, "variant has a content piece");
    return *piece->GetComponent<PrototypePlacementComponent>();
  }

auto ContentKitTests::ShapeHiding(GameObject *root, Vector3 half, float reach, int exitMask, bool entrySideOnly) -> void {
    auto &p = Feature(root);
    auto *piece = p.GetGameObject();
    auto *art = GameRig::FindPart(piece, "Art readable blockout (replaceable)");
    Check(art != nullptr, "hiding spot has its blockout art");
    const Vector3 old = p.item.halfExtents;
    auto at = art->GetComponent<TransformComponent>()->GetTransform();
    at.scale = {half.x / old.x, half.y / old.y, half.z / old.z};
    art->GetComponent<TransformComponent>()->SetTransform(at);
    p.item.halfExtents = half;
    auto pose = piece->GetComponent<TransformComponent>()->GetTransform();
    pose.position.y = half.y; // stands on the floor
    piece->GetComponent<TransformComponent>()->SetTransform(pose);
    Check(HidingAuthoring::SetPoint(p, 0, {0, -half.y, reach}) && HidingAuthoring::SetPoint(p, 1, {0, -half.y, 0}) &&
              HidingAuthoring::SetPoint(p, 2, {0, -half.y, reach}),
          "move hiding anchors");
    p.item.hidingExitMask = exitMask;
    p.item.hidingEntrySideOnly = entrySideOnly;
  }

auto ContentKitTests::Resize(GameObject *root, Vector3 half) -> PrototypePlacementComponent & {
    auto &p = Feature(root);
    auto *piece = p.GetGameObject();
    const Vector3 old = p.item.halfExtents;
    for (auto *child : piece->GetChildren())
      if (ContentAuthoring::IsArtOnly(*child)) {
        auto *t = child->GetComponent<TransformComponent>();
        auto at = t->GetTransform();
        at.scale = {at.scale.x * half.x / old.x, at.scale.y * half.y / old.y, at.scale.z * half.z / old.z};
        t->SetTransform(at);
      }
    p.item.halfExtents = half;
    if (p.item.kind != ContentKind::Ground) {
      auto pose = piece->GetComponent<TransformComponent>()->GetTransform();
      pose.position.y = half.y;
      piece->GetComponent<TransformComponent>()->SetTransform(pose);
    }
    return p;
  }

auto ContentKitTests::LiftOf(const ContentItem &i) -> float {
    if (i.kind == ContentKind::Ground || i.kind == ContentKind::Sound)
      return 0;
    if (i.kind == ContentKind::Checkpoint)
      return i.halfExtents.y - 20;
    return i.role == "marker" ? 0 : i.halfExtents.y;
  }

auto ContentKitTests::Turn(GameObject *o, float yaw) -> void {
    auto *t = o->GetComponent<TransformComponent>();
    auto pose = t->GetTransform();
    pose.rotation = Quaternion::CreateFromEulerAngles({0, yaw, 0});
    t->SetTransform(pose);
  }

auto ContentKitTests::ExportVariants() -> void {
    World w;
    std::size_t next = 0;
    const auto save = [&](GameObject *root) {
      const auto &v = Variants.at(next++);
      std::filesystem::path folder;
      Check(Paths::GetAbsolutePath(std::string(VariantFolder) + v.folder, folder), "variant folder");
      std::filesystem::create_directories(folder);
      SavePrefab(w, *root, v.file, VariantPath(v));
    };
    // A prefab's root cannot itself be a prefab instance: one kit piece under
    // a plain floor-level root named for the variant.
    const auto one = [&](const char *kit, const char *name) {
      auto *root = Child(w, nullptr, name);
      Check(Place(w, kit, kit, {})->SetParent(root), "variant holds its kit piece");
      return root;
    };
    // 1. Doors.
    // One door for every door: lock, key number, unlock condition and key
    // object are its own fields, set per placed door.
    auto *open = one("Door", "문 (잠금 · 열쇠는 인스턴스에서 설정)");
    Feature(open).item.initiallyLocked = false;
    save(open);
    auto *set = Child(w, nullptr, "문과 열쇠 세트");
    auto *setDoor = Place(w, "Door", "문", {});
    auto *setKey = Place(w, "Pickup", "열쇠", {200, 0, 150});
    Check(setDoor->SetParent(set) && setKey->SetParent(set), "group door and key");
    Feature(setDoor).item.initiallyLocked = true;
    Feature(setDoor).requiredKeyObject = Piece(setKey)->GetObjectID();
    save(set);

    // 2. Hiding spots. Table: enter and leave on every side. Cabinet: tall,
    // enter and leave through the front only, camera framing the open front.
    auto *table = one("Hiding Spot", "테이블 은신처");
    ShapeHiding(table, {60, 45, 30}, 72, 15, false);
    save(table);
    auto *cabinet = one("Hiding Spot", "캐비닛 은신처");
    ShapeHiding(cabinet, {45, 95, 35}, 70, 1, true);
    auto &inside = Feature(cabinet).item;
    inside.hidingCameraHeight = 75;
    inside.hidingAimHeight = 60;
    inside.hidingCameraDistance = 120;
    save(cabinet);

    // 3. Triggers. The switch opens the door in the same set.
    auto *pair = Child(w, nullptr, "문 여는 스위치");
    auto *pairDoor = Place(w, "Door", "문", {});
    auto *lever = Place(w, "Switch", "스위치", {-160, 0, 90});
    Check(pairDoor->SetParent(pair) && lever->SetParent(pair), "group switch and door");
    Feature(pairDoor).item.initiallyLocked = true;
    auto steps = ContentAuthoring::Steps(Piece(lever));
    Check(steps.size() == 1, "switch has one step");
    auto *open1 = const_cast<TriggerActionComponent *>(steps.front());
    open1->action = 3; // 문 열기
    open1->SetTargetReference(&Feature(pairDoor));
    save(pair);
    auto *say = one("Trigger", "자막 트리거");
    auto sayStep = ContentAuthoring::Steps(Piece(say));
    Check(sayStep.size() == 1, "trigger has one step");
    const_cast<TriggerActionComponent *>(sayStep.front())->text = "여기에 자막을 입력하세요";
    save(say);
    auto *call = one("Trigger", "적 호출 트리거");
    auto callStep = ContentAuthoring::Steps(Piece(call));
    Check(callStep.size() == 1, "trigger has one step");
    auto *noise = const_cast<TriggerActionComponent *>(callStep.front());
    noise->action = 17; // 강제 소음: Stitch comes to the trigger
    noise->target = "$self";
    noise->text.clear();
    noise->value = 1500;
    save(call);

    // 4. Structure. Walls keep the kit height and thickness; floors are flat
    // ground patches; a ramp and stairs rise `groundRise` toward +z.
    for (float length : {100.f, 200.f, 400.f}) {
      auto *wall = one("Wall", ("벽 " + std::to_string(int(length))).c_str());
      Resize(wall, {length / 2, 160, 6.75f});
      save(wall);
    }
    for (float size : {200.f, 400.f}) {
      auto *floor = one("Floor", ("바닥 " + std::to_string(int(size))).c_str());
      Resize(floor, {size / 2, 10, size / 2});
      save(floor);
    }
    const Vector3 slope{100, 10, 200}; // 200 wide, 400 long
    const float rise = 100;
    auto *ramp = one("Floor", "경사로 (높이 100, +z 방향으로 올라감)");
    Resize(ramp, slope).item.groundRise = rise;
    {
      auto *art = GameRig::FindPart(Piece(ramp), "Art (replaceable)");
      Check(art != nullptr, "floor has its art");
      auto at = art->GetComponent<TransformComponent>()->GetTransform();
      const float run = slope.z * 2;
      at.rotation = Quaternion::CreateFromEulerAngles({-std::atan2(rise, run) * 57.29578f, 0, 0});
      at.scale.z = std::sqrt(run * run + rise * rise) / 100;
      at.position.y = rise / 2 - 10;
      art->GetComponent<TransformComponent>()->SetTransform(at);
    }
    save(ramp);
    // Stairs: the floor's own art is the first step, the rest are plain art.
    constexpr int stairSteps = 5;
    auto *stairs = one("Floor", "계단 (5단, 높이 100, +z 방향으로 올라감)");
    auto &stair = Resize(stairs, slope);
    stair.item.groundRise = rise;
    stair.item.order = stairSteps;
    const float tread = slope.z * 2 / stairSteps;
    for (int k = 1; k <= stairSteps; ++k) {
      const float top = rise * k / stairSteps;
      GameObject *box = nullptr;
      if (k == 1)
        box = GameRig::FindPart(Piece(stairs), "Art (replaceable)");
      else
        box = Box(w, stairs, "Art step " + std::to_string(k) + " (replaceable)", {});
      Check(box != nullptr, "stairs step art");
      Transform at;
      at.position = {0, top / 2, -slope.z + tread * (k - .5f)};
      at.scale = {slope.x / 50, top / 100, tread / 100};
      box->GetComponent<TransformComponent>()->SetTransform(at);
    }
    save(stairs);
    auto *furniture = one("Block", "낮은 가구 (책상·상자 크기 충돌)");
    Resize(furniture, {60, 40, 40});
    save(furniture);
    auto *pillar = one("Block", "기둥");
    Resize(pillar, {30, 150, 30});
    save(pillar);

    // 5. Passages. A crawl hole with a wall on each side (the walls turn to
    // run along the passage's wall line), and a gap only one person wide.
    auto *hole = Child(w, nullptr, "벽 사이 기어가는 구멍");
    Check(Place(w, "Crawl Passage", "기어가는 구멍", {})->SetParent(hole), "hole holds its passage");
    for (float side : {-1.f, 1.f}) {
      auto *wall = Place(w, "Wall", "벽", {0, 0, side * (60.75f + 100)});
      Turn(wall, 90);
      Check(wall->SetParent(hole), "hole holds its side walls");
      Resize(wall, {100, 160, 6.75f});
    }
    save(hole);
    auto *gap = Child(w, nullptr, "좁은 틈 (폭 100)");
    for (float side : {-1.f, 1.f}) {
      auto *wall = Place(w, "Wall", "벽", {0, 0, side * (50 + 6.75f)});
      Check(wall->SetParent(gap), "gap holds its walls");
      Resize(wall, {100, 160, 6.75f});
    }
    save(gap);

    // 6. Items: values only, the art stays the kit's.
    auto *key = one("Pickup", "작은 열쇠");
    Resize(key, {12, 4, 6}).item.interactionRadius = 90;
    save(key);
    auto *shortLure = one("Lure", "짧은 유인물 (5초 · 1200)");
    Feature(shortLure).item.mechanismSeconds = 5;
    Feature(shortLure).item.mechanismRadius = 1200;
    save(shortLure);
    auto *longLure = one("Lure", "긴 유인물 (12초 · 2500)");
    Feature(longLure).item.mechanismSeconds = 12;
    Feature(longLure).item.mechanismRadius = 2500;
    save(longLure);

    // 7. Props: the same function in other shapes.
    auto *vase = one("Breakable", "깨지는 꽃병");
    Resize(vase, {15, 35, 15});
    save(vase);
    auto *crate = one("Breakable", "부서지는 상자");
    Resize(crate, {35, 35, 35});
    save(crate);
    auto *board = one("Noise Prop", "삐걱이는 바닥판");
    Resize(board, {40, 2, 40}).item.interactionRadius = 60;
    save(board);

    // 8. Signs: only the text changes.
    auto *warning = one("Sign", "경고 표지판");
    Feature(warning).item.triggerActions = "위험: 이 앞에서는 소리를 내지 마세요";
    save(warning);
    auto *direction = one("Sign", "방향 표지판");
    Feature(direction).item.triggerActions = "출구 →";
    save(direction);

    // 9. Puzzles: tuning only (the kit puzzles carry no story flags).
    auto *easy = one("Generator Puzzle", "쉬운 발전기 (3번 성공 · 실수 5번)");
    Feature(easy).item.puzzleCount = 3;
    Feature(easy).item.puzzleMistakes = 5;
    save(easy);
    auto *hard = one("Wiring Puzzle", "어려운 배선 (8칸 · 실수 2번)");
    Feature(hard).item.puzzleCount = 8;
    Feature(hard).item.puzzleMistakes = 2;
    save(hard);

    // 10. A room, its shutter and the panel that controls it, linked by object.
    auto *ward = Child(w, nullptr, "방 · 셔터 · 보안 제어판 세트");
    auto *room = Place(w, "Room", "방", {});
    auto *gate = Place(w, "Shutter", "셔터", {0, 0, 300});
    auto *panel = Place(w, "Security Panel", "보안 제어판", {200, 0, 420});
    Check(room->SetParent(ward) && gate->SetParent(ward) && panel->SetParent(ward), "group room, shutter and panel");
    Feature(gate).ownerRoomObject = Piece(room)->GetObjectID();
    Feature(panel).monitoredShutterObject = Piece(gate)->GetObjectID();
    save(ward);

    // 11. Conveyors: length, ride time and both ends move together.
    for (float length : {200.f, 800.f}) {
      auto *belt = one("Conveyor", ("컨베이어 " + std::to_string(int(length))).c_str());
      auto &b = Resize(belt, {50, 10, length / 2});
      b.item.entryPoint = {0, -10, -(length / 2 + 40)};
      b.item.exitPoint = {0, -10, length / 2 + 40};
      b.item.mechanismSeconds = length / 100;
      save(belt);
    }

    // 12. Sounds. Ambient = Ambient Sound (a WAV, unheard by Stitch). Game
    // sound = a sound row under a content object: a Loop row plays while its
    // condition holds; an event row (Break, Bump...) is what Stitch hears.
    auto *radio = one("Sound Loop", "라디오 잡음 반복");
    {
      auto *row = PieceOf<ObjectSoundEventComponent>(radio);
      Check(row != nullptr, "sound loop has its row");
      row->GetComponent<ObjectSoundEventComponent>()->sfxID = "radio_static";
    }
    save(radio);
    auto *loud = one("Breakable", "크게 깨지는 물건 (스티치가 쫓아옴)");
    {
      auto *row = PieceOf<ObjectSoundEventComponent>(loud);
      Check(row != nullptr, "breakable has its break sound row");
      row->GetComponent<ObjectSoundEventComponent>()->radius = 2500;
      row->GetComponent<ObjectSoundEventComponent>()->reaction = 1; // Chase
    }
    save(loud);

    // 13. Everything a new test map needs, in one drop.
    auto *starter = Child(w, nullptr, "새 맵 시작 세트");
    Check(Place(w, "BabyDoll Game", "BabyDoll Game", {})->SetParent(starter) &&
              Place(w, "Player", "Player", {0, 0, -500})->SetParent(starter) &&
              // Player Start carries the default Bear character (visualAsset).
              Place(w, "Player Start", "플레이어 시작", {0, 0, -500})->SetParent(starter),
          "starter set holds the game, the player and its Bear Player Start");
    auto *ground = Place(w, "Floor", "바닥 2000", {});
    Check(ground->SetParent(starter), "starter set holds a floor");
    Resize(ground, {1000, 10, 1000}).item.collision = true;
    Check(Place(w, "Enemy Start", "스티치 시작", {800, 0, 800})->SetParent(starter), "starter set holds Stitch");
    auto *patrol = Place(w, "Patrol Route", "순찰 경로", {600, 0, 600});
    patrol->GetComponent<PatrolRouteComponent>()->initialRoute = true;
    Check(patrol->SetParent(starter), "starter set holds the first patrol route");
    save(starter);
    Check(next == Variants.size(), "every variant written");
    std::printf("[PASS] kit variants exported to %s\n", VariantFolder);
  }

auto ContentKitTests::Place(World &world, const std::string &prefab, const std::string &name, Vector3 position) -> GameObject * {
    const auto source = AssetManager::Get().LoadPrefab(prefab == "Player" ? std::string(PlayerPrefab)
                                                                          : std::string(Folder) + prefab + ".prefab.json");
    Check(source != nullptr, ("load kit prefab " + prefab).c_str());
    Transform t;
    t.position = position;
    auto *o = InstantiatePrefab(world, *source, {.name = name, .transform = t});
    Check(o != nullptr, ("place kit prefab " + prefab).c_str());
    return o;
  }

auto ContentKitTests::Piece(GameObject *root) -> GameObject * {
    if (!root)
      return nullptr;
    if (root->GetComponent<PrototypePlacementComponent>())
      return root;
    for (auto *child : root->GetChildren())
      if (auto *found = Piece(child))
        return found;
    return nullptr;
  }

auto ContentKitTests::Named(World &world, const std::string &name) -> GameObject * {
    for (const auto &o : world.GetGameObjects())
      if (o->GetName() == name && !o->IsPendingDestroy())
        return o.get();
    return nullptr;
  }

auto ContentKitTests::Shown(const char *type, const std::string &field) -> bool {
    const auto *t = TypeRegistry<Component>::Get().FindByName(type);
    Check(t != nullptr, type);
    bool shown = false;
    TypeRegistry<Component>::ForEachField(*t, [&](const FieldInfo<Component> &f) {
      if ((f.name == field || f.name == field + "View") && f.display.visibility != FieldVisibility::Hidden)
        shown = true;
    });
    return shown;
  }

auto ContentKitTests::CheckInspectorViews() -> void {
    Check(Shown("DoorContentComponent", "requiredKeyObject") && Shown("DoorContentComponent", "openSeconds") &&
              !Shown("DoorContentComponent", "puzzleCount") && !Shown("DoorContentComponent", "hidingUses"),
          "door Inspector shows door fields only");
    Check(Shown("HidingContentComponent", "hidingUses") && !Shown("HidingContentComponent", "hidingExitToward") &&
              !Shown("HidingContentComponent", "hidingEntrySideOnly") && Shown("PrototypeHidingAnchorComponent", "directionLeft") &&
              !Shown("HidingContentComponent", "hidingExitMask") && !Shown("HidingContentComponent", "requiredKeyID"),
          "hiding spot Inspector shows hiding fields only");
    Check(Shown("ShutterContentComponent", "ownerRoomObject") && Shown("ShutterContentComponent", "openSeconds"),
          "shutter Inspector shows door and shutter fields");
    Check(Shown("PrototypePlacementComponent", "puzzleCount") && Shown("PrototypePlacementComponent", "hidingUses"),
          "older maps' PrototypePlacementComponent shows every field");
    Check(Shown("GroundContentComponent", "groundRise") && Shown("CheckpointContentComponent", "respawnOffset") &&
              Shown("BreakableContentComponent", "soundRadius") && !Shown("BreakableContentComponent", "keyID"),
          "floor, checkpoint and breakable Inspectors show their own fields");
    const auto *sign = TypeRegistry<Component>::Get().FindByName("ReadableContentComponent");
    const auto *text = sign ? TypeRegistry<Component>::FindField(*sign, "triggerActionsView") : nullptr;
    Check(text && text->display.displayName.starts_with("표지판 문구"), "a sign's text field is labelled as sign text");
    const auto *door = TypeRegistry<Component>::Get().FindByName("DoorContentComponent");
    const auto *saved = TypeRegistry<Component>::FindField(*door, "requiredKeyID");
    Check(saved && !saved->isTransient && saved->display.visibility == FieldVisibility::Hidden,
          "door still saves under the same field names");
  }

auto ContentKitTests::BuildMap() -> void {
    CheckInspectorViews();
    World scratch;
    // Variant and set prefabs from the editor's prefab folder.
    const auto variant = [&](const Variant &v, const std::string &name, Vector3 position) {
      const auto source = AssetManager::Get().LoadPrefab(VariantPath(v));
      Check(source != nullptr, ("load variant " + std::string(v.file)).c_str());
      Transform t;
      t.position = position;
      auto *copy = InstantiatePrefab(scratch, *source, {.name = name, .transform = t});
      Check(copy != nullptr, ("drop variant " + std::string(v.file)).c_str());
      return copy;
    };
    // The map starts from the starter set: game, player, Bear Player Start,
    // floor, Stitch and his first route in one drop. Only the floor grows.
    auto *starter = variant(Variants[33], "Kit starter set", {});
    auto *starterFloor = PieceOf<GroundContentComponent>(starter);
    Check(starterFloor != nullptr, "starter set has a floor");
    Resize(starterFloor, {2500, 10, 2500});
    Place(scratch, "Door", "Kit door", {-600, 0, 0});
    Place(scratch, "Hiding Spot", "Kit hiding", {0, 0, 700});
    auto *trigger = Place(scratch, "Trigger", "Kit trigger", triggerPosition);
    // "Just add a component": one more step on the placed trigger.
    auto flag = std::make_unique<TriggerActionComponent>();
    flag->action = 1;
    flag->target = "kit.entered";
    flag->value = 1;
    flag->order = 5;
    auto *stepObject = scratch.CreateGameObject("트리거 실행 단계", {});
    Check(stepObject->SetParent(trigger), "add step under placed trigger");
    stepObject->AddComponent(std::move(flag));
    // Every kit piece dropped at floor level, in a row behind the start.
    for (std::size_t n = 0; n < Drops.size(); ++n)
      Place(scratch, Drops[n], "Kit drop " + Drops[n], {-1200.f + 290.f * n, 0, -1150});
    for (std::size_t n = 0; n < Drops2.size(); ++n)
      Place(scratch, Drops2[n], "Kit drop " + Drops2[n], {1700, 0, -2000.f + 350.f * n});
    Place(scratch, "Checkpoint", "Kit checkpoint", CheckpointSpot);
    for (const auto &[name, position] : Drops3)
      Place(scratch, name, "Kit drop " + name, position);
    // The room set, dropped twice: each panel controls its own shutter.
    for (int n = 0; n < 2; ++n)
      variant(Variants[28], std::string("Kit room set ") + char('A' + n), {-2000.f, 0, -1500.f + 2000.f * n});
    // The door-and-key set, dropped twice: each door links its own key.
    for (int n = 0; n < 2; ++n) {
      auto *copy = variant(Variants[1], std::string("Kit set ") + char('A' + n), {1000.f, 0, -300.f + 600.f * n});
      auto *door = PieceOf<DoorContentComponent>(copy);
      auto *key = PieceOf<PickupContentComponent>(copy);
      Check(door && key && door->GetComponent<PrototypePlacementComponent>()->requiredKeyObject == key->GetObjectID(),
            "a dropped set's door links the key in the same set");
    }
    for (const auto &[index, position] : VariantSpots)
      variant(Variants[index], std::string("Kit variant ") + Variants[index].file, position);

    auto captured = CaptureWorld(scratch);
    Check(captured.has_value(), "kit map captures with registered components only");
    rapidjson::Document d;
    d.SetObject();
    rapidjson::Value objects;
    Check(WriteGameObjects(captured->objects, AssetManager::Get(), d.GetAllocator(), objects, "kit map"),
          "kit map saves prefab instances");
    std::string camera;
    for (const auto &o : scratch.GetGameObjects())
      if (o->GetComponent<CameraComponent>() && o->GetComponent<ContentMapComponent>())
        camera = o->GetObjectID().ToString();
    Check(!camera.empty(), "game prefab brings the camera");
    d.AddMember("activeCamera", rapidjson::Value(camera.c_str(), d.GetAllocator()), d.GetAllocator());
    d.AddMember("objects", objects, d.GetAllocator());
    Check(Paths::GetAbsolutePath("Intermediate/ContentKit.level.json", mapPath) &&
              WriteJsonFile(mapPath, d, "kit map"),
          "write kit map");
    Check(editor->OpenLevel(mapPath, selection), "editor opens the kit map");

    // Art swap in the editor: the door keeps its function with new art.
    // The prefab root is a floor-level point; the door piece is its child.
    for (const auto &o : edit->GetWorld()->GetGameObjects())
      if (o->GetName() == "Kit door")
        for (auto *child : o->GetChildren())
          if (child->GetComponent<PrototypePlacementComponent>())
            doorObject = child->GetObjectID();
    auto *door = edit->GetWorld()->FindGameObject(doorObject);
    Check(door && ContentAuthoring::ReplaceArt(*door->GetComponent<PrototypePlacementComponent>(),
                                               "Game/Content/BabyDoll/Geometry/Ring.gltf"),
          "replace door art from the Inspector field");
    int art = 0;
    for (auto *child : door->GetChildren())
      if (!child->IsPendingDestroy() && ContentAuthoring::IsArtOnly(*child))
        ++art;
    Check(art == 1 && GameRig::FindPart(door, "Art"), "door now carries only the new art");

    World &w = *edit->GetWorld();
    for (const auto &name : Drops) {
      auto *piece = Piece(Named(w, "Kit drop " + name));
      Check(piece != nullptr, ("saved map keeps the dropped " + name).c_str());
      dropPieces.push_back(piece->GetObjectID());
    }
    for (const auto &name : Drops2) {
      auto *piece = Piece(Named(w, "Kit drop " + name));
      Check(piece != nullptr, ("saved map keeps the dropped " + name).c_str());
      drop2Pieces.push_back(piece->GetObjectID());
    }
    checkpointPiece = Piece(Named(w, "Kit checkpoint"))->GetObjectID();
    for (const auto &[name, position] : Drops3) {
      auto *piece = Piece(Named(w, "Kit drop " + name));
      Check(piece != nullptr, ("saved map keeps the dropped " + name).c_str());
      drop3Pieces[name] = piece->GetObjectID();
    }
    // Each room set keeps its links: shutter -> its room, panel -> its shutter.
    for (const char *set : {"Kit room set A", "Kit room set B"}) {
      auto *root = Named(w, set);
      auto *room = PieceOf<AreaContentComponent>(root);
      auto *gate = PieceOf<ShutterContentComponent>(root);
      auto *panel = PieceOf<SecurityPanelContentComponent>(root);
      Check(room && gate && panel &&
                gate->GetComponent<PrototypePlacementComponent>()->ownerRoomObject == room->GetObjectID() &&
                panel->GetComponent<PrototypePlacementComponent>()->monitoredShutterObject == gate->GetObjectID(),
            "a dropped room set links its own room, shutter and panel");
      roomSets.push_back({room->GetObjectID(), gate->GetObjectID(), panel->GetObjectID()});
    }
    Check(roomSets[0][1] != roomSets[1][1], "two room sets have their own shutters");
    // The game, player, Stitch and route all come from the starter set.
    auto *starterRoot = Named(w, "Kit starter set");
    Check(starterRoot && GameRig::Find(w, "player") && PieceOf<EnemyStartContentComponent>(starterRoot) &&
              PieceOf<PatrolRouteComponent>(starterRoot) && PieceOf<ContentMapComponent>(starterRoot),
          "kit map is built on the New Map Starter Set");
    // Every content piece of each variant (some hold several kit pieces).
    for (const auto &[index, position] : VariantSpots) {
      std::vector<GameObject *> open{Named(w, std::string("Kit variant ") + Variants[index].file)};
      while (!open.empty()) {
        auto *o = open.back();
        open.pop_back();
        if (o->GetComponent<PrototypePlacementComponent>())
          variantAll[index].push_back(o->GetObjectID());
        for (auto *child : o->GetChildren())
          open.push_back(child);
      }
    }
    for (const auto &[index, position] : VariantSpots) {
      auto *piece = Piece(Named(w, std::string("Kit variant ") + Variants[index].file));
      Check(piece != nullptr, "saved map keeps the dropped variant");
      variantPieces[index] = piece->GetObjectID();
      if (index == 4) // Door Switch
        switchPiece = PieceOf<SwitchContentComponent>(Named(w, std::string("Kit variant ") + Variants[index].file))
                          ->GetObjectID();
    }
    for (const char *set : {"Kit set A", "Kit set B"}) {
      auto *root = Named(w, set);
      auto *setDoor = PieceOf<DoorContentComponent>(root);
      auto *setKey = PieceOf<PickupContentComponent>(root);
      Check(setDoor && setKey &&
                setDoor->GetComponent<PrototypePlacementComponent>()->requiredKeyObject == setKey->GetObjectID(),
            "the saved map keeps each set's door-to-key link");
      setPieces.push_back({setDoor->GetObjectID(), setKey->GetObjectID()});
    }

    for (const auto &o : edit->GetWorld()->GetGameObjects())
      authored.insert(o->GetObjectID());
    Check(editor->StartPlay(selection), "kit map starts Play");
  }

auto ContentKitTests::OnUpdate(const InputState &, float) -> void {
    if (overview && done && crawlCapture >= 0) {
      if (crawlFrame < 100000)
        CrawlCapture();
      return;
    }
    if (overview && done && captureFrame > -1000 && captureFrame < 1000) {
      CaptureView();
      return;
    }
    if (exporting || done)
      return;
    if (PrototypeMap::active)
      PrototypeMap::active->Prepare();
    if (++frame < 3 || !PrototypeMap::active || !PrototypeMap::active->IsReady()) {
      if (frame > 600)
        throw std::runtime_error("kit map Play did not become ready");
      return;
    }
    done = true;
    if (overview && crawlCapture >= 0) {
      crawlFrame = -620; // the map intro, as the first --view-at view
      CrawlCapture();
      return;
    }
    if (overview && hideCamera) {
      auto &a = *PrototypeMap::active->GetSession();
      int table = -1;
      for (auto &b : a.contentScene->gameplay)
        if (b.table >= 0)
          table = b.table;
      Check(table >= 0, "map has a hiding spot");
      a.TeleportForTest(a.tables[table]->interactionPosition);
      a.paused = false;
      a.SetCaptured(true); // as after clicking the game view: input reaches the game
      a.Interact(table);
      const auto &t = *a.tables[table];
      std::printf("  entered hiding spot %d mode %d center (%.0f %.0f %.0f) entry (%.0f %.0f %.0f)\n", table,
                  int(a.player->GetMode()), t.center.x, t.center.y, t.center.z, t.interactionPosition.x,
                  t.interactionPosition.y, t.interactionPosition.z);
      captureFrame = -100; // let the camera blend in before the readback
      CaptureView();
      return;
    }
    if (overview && !views.empty()) {
      StandAtView();
      CaptureView();
      return;
    }
    if (overview) {
      captureFrame = 0; // first the start view, then the walk
      CaptureView();
      return;
    }
    auto &a = *PrototypeMap::active->GetSession();
    auto *authoredModel = a.playerCharacter.IsCustom()
                              ? GameRig::FindPart(a.playerVisual, "Authored Player model")
                              : nullptr;
    if (a.playerCharacter.IsCustom())
      Check(authoredModel && a.playerHandAnchor && a.playerHandAnchor->GetParent() == a.playerObject,
            "configured player model and hand anchor are bound to the placed player");
    int created = 0;
    for (const auto &o : play->GetWorld()->GetGameObjects())
      if (!o->IsPendingDestroy() && !authored.contains(o->GetObjectID())) {
        bool character = o.get() == a.playerHandAnchor;
        for (auto *n = o.get(); n && !character; n = n->GetParent())
          character = n == authoredModel || n->GetName() == "Player Start character";
        if (character)
          continue;
        ++created;
        std::printf("  created at Play: %s\n", o->GetName().c_str());
      }
    Check(created == 0, "kit map: Play creates only configured character visuals and hand anchor (gameplay actors are placed)");
    const auto p = a.player->GetPosition();
    Check(std::abs(p.x - startPosition.x) < 1 && std::abs(p.z - startPosition.z) < 1, "player begins where the Player prefab was placed");
    Check(a.monsterPlaced, "Stitch is active from the placed Enemy Start");
    const auto route = PatrolRouteAuthoring::Find(*a.world, {});
    Check(route && route->points.size() == 3, "Stitch uses the placed initial patrol route");

    // Door with replaced art still opens, and the new art moves with it.
    ContentGameplayBinding *door = nullptr;
    for (auto &b : a.contentScene->gameplay)
      if (b.door && a.contentScene->placedRoots.at(b.item.id) == doorObject)
        door = &b;
    Check(door != nullptr, "door with new art is still a working door");
    auto *doorRoot = a.world->FindGameObject(doorObject);
    const auto closed = doorRoot->GetComponent<TransformComponent>()->GetWorldTransform();
    Check(std::abs(closed.position.x + 600) < 1 && std::abs(closed.position.y - door->item.halfExtents.y) < 1,
          "door dropped at floor level stands on the floor in Play");
    door->door->Restore({false, true, 1});
    a.StepContentGameplay(0);
    PrototypeCommand command;
    const auto opened = doorRoot->GetComponent<TransformComponent>()->GetWorldTransform();
    Check(PrototypeMath::Length(opened.position - closed.position) > 1 || std::abs(opened.rotation.y - closed.rotation.y) > .01f,
          "opening moves the door and its new art");

    // Trigger from a prefab plus one added step component.
    a.player->Teleport(triggerPosition);
    for (int n = 0; n < 4; ++n) {
      a.scenarioOverlaps->MovePlayer(triggerPosition);
      (void)a.world->GetPhysicsScene().Update(1.f / 60);
      a.StepScenario(command, 1.f / 120);
    }
    Check(a.levelScenario->Flag("kit.entered"), "placed trigger runs the step added as a component");

    // Every kit piece dropped at floor level stands on the floor in Play.
    const auto binding = [&](ObjectID id) -> ContentGameplayBinding * {
      for (auto &b : a.contentScene->gameplay)
        if (a.contentScene->placedRoots.at(b.item.id) == id)
          return &b;
      return nullptr;
    };
    for (std::size_t n = 0; n < Drops.size(); ++n) {
      auto *piece = a.world->FindGameObject(dropPieces[n]);
      const auto *placement = piece ? piece->GetComponent<PrototypePlacementComponent>() : nullptr;
      const float y = piece ? piece->GetComponent<TransformComponent>()->GetWorldTransform().position.y : -1e9f;
      std::printf("  %s: y %.1f half height %.1f\n", Drops[n].c_str(), y, placement ? placement->item.halfExtents.y : -1.f);
      Check(placement && std::abs(y - placement->item.halfExtents.y) < 1,
            ("dropped " + Drops[n] + " stands on the floor in Play").c_str());
    }
    // Two copies of the door-and-key set: each door opens with its own key only.
    int keys[2] = {};
    for (int n = 0; n < 2; ++n) {
      auto *setDoor = binding(setPieces[n].first);
      auto *setKey = binding(setPieces[n].second);
      Check(setDoor && setDoor->door && setKey, "set door and key work in Play");
      std::printf("  set %c: door key %d, key %d\n", char('A' + n), setDoor->door->keyID, setKey->item.keyID);
      Check(setDoor->door->keyID == setKey->item.keyID && setKey->item.keyID > 0, "a set's door opens with the key in the same set");
      keys[n] = setKey->item.keyID;
    }
    Check(keys[0] != keys[1], "two copies of the set get different key numbers");

    // ---- Variant prefabs (Game/Content/Prefabs).
    for (std::size_t index : {0u, 2u, 3u, 4u}) {
      auto *piece = a.world->FindGameObject(variantPieces.at(index));
      const auto *placement = piece ? piece->GetComponent<PrototypePlacementComponent>() : nullptr;
      const float y = piece ? piece->GetComponent<TransformComponent>()->GetWorldTransform().position.y : -1e9f;
      Check(placement && std::abs(y - placement->item.halfExtents.y) < 1,
            (std::string(Variants[index].file) + " stands on the floor in Play").c_str());
    }
    // One door prefab: unlocked as dropped; locking is its 처음 잠김 checkbox.
    auto *unlocked = binding(variantPieces.at(0));
    Check(unlocked && unlocked->door && !unlocked->door->state.locked, "Door starts unlocked");
    auto *tableSpot = binding(variantPieces.at(2));
    auto *cabinetSpot = binding(variantPieces.at(3));
    Check(tableSpot && tableSpot->table >= 0 && tableSpot->item.hidingExitMask == 15 &&
              !tableSpot->item.hidingEntrySideOnly,
          "Table Hiding Spot: enter and leave on every side");
    Check(cabinetSpot && cabinetSpot->table >= 0 && cabinetSpot->item.hidingExitMask == 1 &&
              cabinetSpot->item.hidingEntrySideOnly && std::abs(cabinetSpot->item.hidingCameraHeight - 75) < .01f,
          "Cabinet Hiding Spot: front only, with its own hiding camera");
    // Every allowed side really works in Play: walk up from each of the four
    // entry directions and hide, then leave toward each of the four exits.
    if (tableSpot && tableSpot->table >= 0) {
      auto *table = a.tables[tableSpot->table];
      const auto entries = table->EntryCandidates(a.space, a.config.playerRadius, a.config.playerHeight);
      const auto exits = table->ExitCandidates(a.space, a.config.playerRadius, a.config.playerHeight);
      const auto yawTo = [](Vector3 from, Vector3 to) {
        return std::atan2(to.x - from.x, to.z - from.z) * 57.2957795f;
      };
      for (int d = 0; d < 4; ++d) {
        a.player->SetMode(PlayerMode::Moving);
        a.occupiedTable = -1;
        const Vector3 stand = entries[d].position;
        a.TeleportForTest(stand);
        a.orbit->Reset(stand + Vector3{0, a.config.cameraAimHeight, 0}, yawTo(stand, table->center), a.config);
        a.Present(0); // Selection reads the rendered camera's direction.
        const auto target = a.SelectInteraction();
        std::printf("  hide side %d: stand %.0f/%.0f safe %d allowed-by-rule %d, target kind %d index %d\n", d,
                    stand.x, stand.z, int(entries[d].safe), int(table->AllowsEntryFrom(stand)), int(target.kind),
                    target.index);
        Check(target.kind == BabyDollApplication::InteractionKind::Table && target.index == tableSpot->table,
              ("Table Hiding Spot offers hiding from side " + std::to_string(d)).c_str());
        a.Interact(tableSpot->table);
        Check(a.player->GetMode() == PlayerMode::Hidden,
              ("Table Hiding Spot: hide from side " + std::to_string(d)).c_str());
        if (a.player->GetMode() != PlayerMode::Hidden)
          continue;
        const int e = (d + 1) % 4; // leave by another side than the way in
        a.orbit->Reset(table->center + Vector3{0, a.config.cameraAimHeight, 0}, yawTo(table->center, exits[e].position),
                       a.config);
        a.LeaveTable(false);
        std::printf("  leave toward %d: landed %.0f/%.0f, expected %.0f/%.0f\n", e, a.exitDestination.x,
                    a.exitDestination.z, exits[e].position.x, exits[e].position.z);
        Check(a.player->GetMode() == PlayerMode::Exiting &&
                  PrototypeMath::Distance(a.exitDestination, exits[e].position) < 1,
              ("Table Hiding Spot: looking toward exit " + std::to_string(e) + " leaves there").c_str());
      }
      // A move key held while hidden picks the side, relative to the camera.
      for (auto [forward, right, label] : {std::tuple{0.f, 1.f, "right key"}, std::tuple{0.f, -1.f, "left key"},
                                           std::tuple{-1.f, 0.f, "back key"}}) {
        a.player->SetMode(PlayerMode::Moving);
        a.occupiedTable = -1;
        a.TeleportForTest(entries[0].position);
        const float yaw = yawTo(entries[0].position, table->center);
        a.orbit->Reset(entries[0].position + Vector3{0, a.config.cameraAimHeight, 0}, yaw, a.config);
        a.Interact(tableSpot->table);
        a.orbit->Reset(table->center + Vector3{0, a.config.cameraAimHeight, 0}, yaw, a.config);
        a.hiddenMoveForward = forward;
        a.hiddenMoveRight = right;
        a.LeaveTable(false);
        const Vector3 want = PrototypeMath::Direction(yaw + std::atan2(right, forward) * 57.2957795f);
        Vector3 went = a.exitDestination - table->center;
        went.y = 0;
        std::printf("  hidden + %s: left toward %.2f (1 = exactly that side)\n", label,
                    went.Length() > 0 ? went.Dot(want) / went.Length() : 0.f);
        Check(a.player->GetMode() == PlayerMode::Exiting && went.Length() > 0 && went.Dot(want) / went.Length() > .9f,
              (std::string("Table Hiding Spot: holding the ") + label + " leaves on that side").c_str());
      }
      a.player->SetMode(PlayerMode::Moving);
      a.occupiedTable = -1;
      if (a.levelScenario) {
        // A broken table rolls the player out through the exit and farther (hidePushOutDistance).
        a.TeleportForTest(entries[0].position);
        const float yaw = yawTo(entries[0].position, table->center);
        a.orbit->Reset(entries[0].position + Vector3{0, a.config.cameraAimHeight, 0}, yaw, a.config);
        a.Interact(tableSpot->table);
        auto &block = a.space.obstacles[table->obstacleIndex];
        const bool was = block.enabled;
        block.enabled = false; // the broken table no longer blocks
        a.LeaveTable(true);
        block.enabled = was;
        Vector3 rolled = a.exitDestination - a.exitStart;
        rolled.y = 0;
        std::printf("  broken table push-out %.1f cm\n", rolled.Length());
        Check(a.exitPushOut && rolled.Length() > 100.0f &&
                  rolled.Length() <= a.levelScenario->Tune("hidePushOutDistance", 260) + 300.0f,
              "Table Hiding Spot: a broken table rolls the player out past the exit, farther than 0.7 m");
        a.player->SetMode(PlayerMode::Moving);
        a.occupiedTable = -1;
      }
    }
    // The switch opens the door in its own set, and no other door.
    auto *pairDoor = binding(variantPieces.at(4));
    auto *lever = binding(switchPiece);
    Check(pairDoor && pairDoor->door && lever && pairDoor->door->state.locked, "Door Switch set: switch and locked door");
    a.UseContentGameplay(1, int(lever - a.contentScene->gameplay.data()));
    for (int n = 0; n < 8; ++n)
      a.StepScenario(command, 1.f / 120);
    Check(pairDoor->door->state.targetOpen && !binding(setPieces[0].first)->door->state.targetOpen,
          "Door Switch: pressing the switch opens the door in the same set only");
    // Walking into a trigger variant runs its step.
    const auto enter = [&](Vector3 at) {
      a.player->Teleport(at);
      for (int n = 0; n < 4; ++n) {
        a.scenarioOverlaps->MovePlayer(at);
        (void)a.world->GetPhysicsScene().Update(1.f / 60);
        a.StepScenario(command, 1.f / 120);
      }
    };
    enter(VariantSpots[4].second);
    std::printf("  subtitle: %s\n", a.levelScenario->subtitle.c_str());
    Check(a.levelScenario->subtitle == "여기에 자막을 입력하세요", "Subtitle Trigger shows its subtitle");
    const Vector3 call = VariantSpots[5].second;
    enter(call);
    const auto heard = a.hearing->Hear(call, 0);
    Check(heard && heard->kind == SoundKind::Forced && PrototypeMath::Distance(heard->position, call) < 1,
          "Enemy Call Trigger makes a noise that calls Stitch to it");
    // ---- Phase 2 kit pieces and variants.
    const auto itemOf = [&](ObjectID id) -> const ContentItem * {
      for (const auto &i : a.contentScene->document.items)
        if (auto root = a.contentScene->placedRoots.find(i.id);
            root != a.contentScene->placedRoots.end() && root->second == id)
          return &i;
      return nullptr;
    };
    const auto standsOnFloor = [&](ObjectID id, float lift) {
      auto *piece = a.world->FindGameObject(id);
      const auto *item = itemOf(id);
      const float y = piece ? piece->GetComponent<TransformComponent>()->GetWorldTransform().position.y : -1e9f;
      return item && std::abs(y - lift) < 1;
    };
    for (std::size_t n = 0; n < Drops2.size(); ++n)
      Check(standsOnFloor(drop2Pieces[n], itemOf(drop2Pieces[n]) ? itemOf(drop2Pieces[n])->halfExtents.y : 0),
            ("dropped " + Drops2[n] + " stands on the floor in Play").c_str());
    for (const auto &[index, pieces] : variantAll) {
      if (index < 7) // structure and later
        continue;
      Check(!pieces.empty(), "variant has content pieces");
      for (auto id : pieces) {
        const auto *item = itemOf(id);
        Check(item && standsOnFloor(id, LiftOf(*item)),
              (std::string(Variants[index].file) + " stands on the floor in Play").c_str());
      }
    }
    const auto first = [&](std::size_t index) { return itemOf(variantAll.at(index).front()); };
    Check(std::abs(first(7)->halfExtents.x - 50) < .01f && std::abs(first(8)->halfExtents.x - 100) < .01f &&
              std::abs(first(9)->halfExtents.x - 200) < .01f && first(9)->collision,
          "Wall 100/200/400 are 100, 200 and 400 long and block");
    Check(std::abs(first(11)->halfExtents.z - 200) < .01f && first(11)->kind == ContentKind::Ground, "Floor 400 is ground");
    const auto ground = [&](Vector3 at, float from) { return a.space.GroundHeight(at, from).value_or(-1000.f); };
    std::printf("  ramp: %.1f %.1f, stairs: %.1f %.1f %.1f\n", ground({2200, 0, -401}, 95), ground({2200, 0, -600}, 50),
                ground({2200, 0, -190}, 20), ground({2200, 0, -30}, 60), ground({2200, 0, 195}, 100));
    Check(std::abs(ground({2200, 0, -401}, 95) - 100) < 1 && std::abs(ground({2200, 0, -600}, 50) - 50) < 1,
          "Ramp rises 100 along +z");
    Check(std::abs(ground({2200, 0, -190}, 20) - 20) < .5f && std::abs(ground({2200, 0, -30}, 60) - 60) < .5f &&
              std::abs(ground({2200, 0, 195}, 100) - 100) < .5f,
          "Stairs rise 100 in 5 steps along +z");
    Check(first(14)->collision && std::abs(first(15)->halfExtents.y - 150) < .01f, "furniture and pillar block");
    int passages = 0, walls = 0;
    for (auto id : variantAll.at(16)) {
      const auto *i = itemOf(id);
      passages += i->passageKind == 1 && !i->collision;
      walls += i->collision;
    }
    Check(passages == 1 && walls == 2, "Crawl Hole in Wall: a crawl passage between two walls");
    const float r = a.config.playerRadius, h = a.config.playerHeight;
    Check(a.space.IsFree({2200, 0, 1700}, r, h) && !a.space.IsFree({2200, 0, 1757}, r, h),
          "Narrow Gap: the player fits between its walls");
    Check(std::abs(first(18)->halfExtents.x - 12) < .01f && first(18)->behavior == ContentBehavior::Key,
          "Small Key is a key pickup");
    Check(first(19)->mechanismSeconds == 5 && first(20)->mechanismRadius == 2500 &&
              first(20)->behavior == ContentBehavior::Lure,
          "Short and Long Lure keep their timing");
    for (std::size_t index : {21u, 22u}) {
      auto *pot = binding(variantAll.at(index).front());
      Check(pot && pot->item.behavior == ContentBehavior::BreakablePot && pot->obstacle < a.space.obstacles.size() &&
                a.space.obstacles[pot->obstacle].enabled,
            (std::string(Variants[index].file) + " blocks until it breaks").c_str());
    }
    auto *boardBinding = binding(variantAll.at(23).front());
    Check(boardBinding && boardBinding->item.behavior == ContentBehavior::CymbalToy, "Squeaky Board makes noise");
    // Walking into the checkpoint saves the floor point under it.
    // v5 4.14 SpawnFacing: the authored facing wins over the object rotation.
    if (const auto *pre = itemOf(checkpointPiece))
      for (auto &item : a.contentScene->document.items)
        if (item.id == pre->id)
          item.spawnFacing = 135;
    a.player->Teleport(CheckpointSpot);
    a.CheckContentCheckpoints();
    const auto *save = itemOf(checkpointPiece);
    Check(save && a.contentScene->activatedCheckpoints.contains(save->id) &&
              PrototypeMath::Distance(a.checkpoint.playerPosition, CheckpointSpot) < 1,
          "Checkpoint saves when the player walks in, respawning on its floor point");
    Check(std::abs(a.checkpoint.facingYaw - 135) < .01f,
          "Checkpoint respawn faces its SpawnFacing yaw");
    // ---- Phase 3.
    auto &s = *a.levelScenario;
    const auto tick = [&](float seconds) {
      for (int n = 0; n < int(seconds * 120) + 1; ++n)
        a.StepScenario(command, 1.f / 120);
    };
    const auto closeMini = [&] {
      s.intents.push_back("close");
      tick(.01f);
    };
    const auto use = [&](ContentGameplayBinding *b) { a.UseContentGameplay(1, int(b - a.contentScene->gameplay.data())); };
    for (const auto &[name, id] : drop3Pieces) {
      const auto *item = itemOf(id);
      Check(item && standsOnFloor(id, LiftOf(*item)), ("dropped " + name + " stands on the floor in Play").c_str());
    }
    // 9. Kit puzzles carry no story flags: each copy completes under its own ID.
    const auto dropped = [&](const std::string &name) {
      return binding(dropPieces[std::find(Drops.begin(), Drops.end(), name) - Drops.begin()]);
    };
    auto *generator = dropped("Generator Puzzle");
    auto *wiring = dropped("Wiring Puzzle");
    Check(generator && generator->item.designID.starts_with("content.") &&
              generator->item.completionFlag == generator->item.designID + ".done" && wiring &&
              wiring->item.completionFlag == wiring->item.designID + ".done" &&
              wiring->item.failureSignal == wiring->item.designID + ".alarm",
          "kit puzzles complete and signal under their own ID (no story flags)");
    const auto solve = [&](ContentGameplayBinding *g) {
      use(g);
      Check(s.mini.mode == "generator", "generator opens its puzzle");
      for (int n = 0; n < g->item.puzzleCount; ++n) {
        s.mini.marker = s.mini.target;
        s.intents.push_back("press");
        tick(.01f);
      }
      return s.Flag(g->item.completionFlag);
    };
    Check(solve(generator) && !s.Flag("elevator.power"), "kit generator completes on its own, not the story power");
    closeMini();
    auto *easy = binding(variantAll.at(26).front());
    Check(easy && easy->item.puzzleCount == 3 && solve(easy), "Easy Generator completes after 3 successes");
    closeMini();
    auto *hard = binding(variantAll.at(27).front());
    Check(hard && hard->item.role == "convpanel" && hard->item.puzzleCount == 8 && hard->item.puzzleMistakes == 2,
          "Hard Wiring: 8 slots, 2 mistakes");
    // 10. Room sets: links reach Play, and a panel moves only its own shutter.
    for (const auto &set : roomSets) {
      const auto *room = itemOf(set[0]);
      auto *gate = binding(set[1]);
      auto *panel = binding(set[2]);
      Check(room && gate && panel && room->role == "room" && gate->item.ownerRoom == room->designID &&
                panel->item.monitoredShutter == gate->item.designID,
            "room set: shutter belongs to its room, panel watches its shutter");
    }
    auto *panelA = binding(roomSets[0][2]);
    auto *gateA = binding(roomSets[0][1]);
    auto *gateB = binding(roomSets[1][1]);
    s.flags.erase("security.learned");
    use(panelA);
    Check(s.mini.mode == "secpanel" && s.readID == panelA->item.designID && !s.Flag("security.learned"),
          "a room set's panel opens its own controls (no story lesson)");
    s.intents.push_back("shutter|" + panelA->item.monitoredShutter);
    tick(.01f);
    Check(s.shutters[gateA->item.designID].closed && !s.shutters[gateB->item.designID].closed,
          "the panel closes its own shutter only");
    s.intents.push_back("shutter|" + panelA->item.monitoredShutter);
    tick(.01f);
    Check(!s.shutters[gateA->item.designID].closed, "the panel opens its shutter again");
    closeMini();
    // 11. Conveyor: board at the near end, ride, get off past the far end.
    auto *belt = binding(drop3Pieces.at("Conveyor"));
    Check(belt && belt->item.role == "conveyor", "Conveyor is a ride");
    const auto beltMatrix = belt->item.transform.ToMatrix();
    const auto boardAt = beltMatrix.TransformPoint(belt->item.entryPoint);
    const auto dropAt = beltMatrix.TransformPoint(belt->item.exitPoint);
    a.player->Teleport(boardAt);
    use(belt);
    Check(s.ride == 3, "Conveyor: using it boards at its near end");
    tick(belt->item.mechanismSeconds + .2f);
    std::printf("  conveyor: ride %.1f at (%.0f %.0f %.0f) drop-off (%.0f %.0f %.0f)\n", s.ride, a.player->GetPosition().x,
                a.player->GetPosition().y, a.player->GetPosition().z, dropAt.x, dropAt.y, dropAt.z);
    Check(s.ride == 0 && s.Flag(belt->item.designID + ".done") &&
              PrototypeMath::Distance(a.player->GetPosition(), dropAt) < 1,
          "Conveyor carries the player to its drop-off point and completes");
    const auto *longBelt = itemOf(variantAll.at(30).front());
    const auto *shortBelt = itemOf(variantAll.at(29).front());
    Check(longBelt && std::abs(longBelt->halfExtents.z - 400) < .01f && std::abs(longBelt->exitPoint.z - 440) < .01f &&
              std::abs(longBelt->entryPoint.z + 440) < .01f && std::abs(longBelt->mechanismSeconds - 8) < .01f &&
              shortBelt && std::abs(shortBelt->mechanismSeconds - 2) < .01f,
          "Conveyor 200 / 800: ends and ride time follow the length");
    // 12. Sounds: game loops play under a placed point; ambient is a WAV.
    const auto loopOn = [&](ObjectID owner) {
      for (const auto &loop : a.soundLoops)
        if (loop.owner == owner)
          return true;
      return false;
    };
    Check(loopOn(drop3Pieces.at("Sound Loop")) && loopOn(variantAll.at(31).front()) && a.HasAuthoredLoop("radio_static"),
          "Sound Loop and Radio Static Loop play in Play");
    const auto *air = itemOf(drop3Pieces.at("Ambient Sound"));
    Check(air && air->kind == ContentKind::Sound && air->looping && air->asset.ends_with("exhibition_air.wav"),
          "Ambient Sound loops its WAV");
    const auto *loudItem = itemOf(variantAll.at(32).front());
    bool chase = false;
    if (const auto rules = loudItem ? a.objectSounds->instanceRules.find(loudItem->id) : a.objectSounds->instanceRules.end();
        rules != a.objectSounds->instanceRules.end())
      for (const auto &rule : rules->second)
        chase |= rule.event == "Break" && std::abs(rule.radius - 2500) < .01f && rule.reaction == StitchState::Chase &&
                 !rule.ignore;
    Check(chase, "Loud Breakable: Stitch hears it break from 2500 and chases");
    // ---- Third-person camera from the Player prefab.
    {
      const ThirdPersonCameraComponent defaults;
      Check(a.playerObject->GetComponent<ThirdPersonCameraComponent>() &&
                a.config.cameraRecenterDelay == defaults.recenterDelay &&
                a.config.cameraIgnoreThinObstacles == defaults.ignoreThinObstacles &&
                a.config.cameraHideCharacterDistance == defaults.hideCharacterDistance &&
                a.config.cameraDistance == defaults.distance,
            "Player prefab brings its third-person camera settings into Play");
      // A thin pole does not pull the camera in; a wall still does.
      GameplaySpace probe;
      probe.obstacles.push_back({{-10, 0, 90}, {10, 300, 110}, true, false, 0, false});
      probe.obstacles.push_back({{-500, 0, 290}, {500, 300, 310}, true, false, 0, false});
      const float pole = probe.CameraDistance({0, 150, 0}, {0, 0, 1}, 400, 18, std::nullopt, 30);
      const float strict = probe.CameraDistance({0, 150, 0}, {0, 0, 1}, 400, 18);
      std::printf("  camera past a 20 cm pole: %.0f (without the option %.0f)\n", pole, strict);
      Check(pole > 250 && pole < 290 && strict < 90, "thin props do not pull the camera in, walls still do");
      // Mouse left alone while walking: the view turns back behind the character.
      a.orbit->Reset(a.player->GetPosition() + Vector3{0, a.config.cameraAimHeight, 0}, 0, a.config);
      a.orbit->LookDegrees(40, 30, 1, a.config);
      for (int n = 0; n < 480; ++n) // 1 s of looking, the 2 s wait, then turning
        a.orbit->Recenter(0, true, n < 60, 1.f / 60, a.config);
      std::printf("  recenter: yaw %.1f pitch %.1f\n", a.orbit->GetYaw(), a.orbit->GetPitch());
      Check(std::abs(a.orbit->GetYaw()) < 5 && std::abs(a.orbit->GetPitch() - 12) < 3,
            "left alone, the camera turns back behind the character and levels");
      // Backed against a wall, the camera ends inside the doll: it is hidden.
      const auto *wall = itemOf(variantAll.at(9).front());
      const Vector3 against{wall->transform.position.x, 0, wall->transform.position.z + wall->halfExtents.z + a.config.playerRadius + 2};
      a.player->Teleport(against);
      a.previousPlayerPosition = against;
      a.orbit->Reset(against + Vector3{0, a.config.cameraAimHeight, 0}, 0, a.config); // facing away from the wall
      a.Present(0);
      const auto eye = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldTransform().position;
      std::printf("  camera against the wall: %.0f cm behind, character hidden %d\n", against.z - eye.z,
                  int(a.characterHiddenByCamera));
      Check(a.playerAnimator ? !a.characterHiddenByCamera : a.characterHiddenByCamera,
            "near-camera hiding applies to the voxel doll; animated characters retain current visibility");
      a.player->Teleport({a.player->GetPosition().x, 0, a.player->GetPosition().z + 600});
      a.previousPlayerPosition = a.player->GetPosition();
      a.orbit->Reset(a.player->GetPosition() + Vector3{0, a.config.cameraAimHeight, 0}, 0, a.config);
      a.Present(0);
      Check(!a.characterHiddenByCamera, "in the open the character stays visible");
    }
    // Crawl passage camera: behind the doorway entered, looking down the passage.
    {
      const auto *hole = itemOf(dropPieces[std::find(Drops.begin(), Drops.end(), "Crawl Passage") - Drops.begin()]);
      Check(hole != nullptr, "kit crawl passage is in Play");
      const auto m = hole->transform.ToMatrix();
      const Vector3 holeStart = m.TransformPoint(hole->entryPoint), holeEnd = m.TransformPoint(hole->exitPoint);
      int index = -1;
      for (std::size_t n = 0; n < a.traversal->links.size(); ++n)
        if (PrototypeMath::Distance(a.traversal->links[n].start, holeStart) < 1)
          index = int(n);
      Check(index >= 0 && a.traversal->links[index].cameraAlongPassage, "kit crawl passage uses the doorway camera");
      for (bool fromEnd : {false, true}) {
        const Vector3 entry = fromEnd ? holeEnd : holeStart, exit = fromEnd ? holeStart : holeEnd;
        a.player->SetMode(PlayerMode::Moving);
        a.player->Teleport(entry);
        Check(a.traversal->Begin(index, *a.player, a.config, &a.space), "crawl into the kit passage");
        const auto shot = a.traversal->GetCameraShot(a.player->GetPosition());
        Vector3 travel = exit - entry, look = shot ? shot->target - shot->position : Vector3{};
        travel.y = look.y = 0;
        const float along = travel.Length() > 0 && look.Length() > 0 ? travel.Dot(look) / (travel.Length() * look.Length()) : 0;
        const float behind = shot ? (entry - shot->position).Dot(travel) : 0;
        std::printf("  crawl camera from %s: along %.3f, behind the doorway %.0f\n", fromEnd ? "exit" : "entry", along, behind);
        Check(shot && along > .999f && behind > 0,
              fromEnd ? "crawl camera from the far end: behind that doorway, looking down the passage"
                      : "crawl camera: behind the doorway, looking down the passage");
        a.traversal->Reset();
        a.player->SetMode(PlayerMode::Moving);
      }
    }
    // The cabinet's own hiding camera: player enters from the front.
    a.TeleportForTest(a.tables[cabinetSpot->table]->interactionPosition);
    a.Interact(cabinetSpot->table);
    Check(a.player->GetMode() == PlayerMode::Hidden, "player hides in the Cabinet Hiding Spot");
    // Reading a sign opens it with the variant's own text.
    auto *warning = binding(variantAll.at(24).front());
    Check(warning && warning->item.role == "sign", "Warning Sign is a readable sign");
    a.UseContentGameplay(1, int(warning - a.contentScene->gameplay.data()));
    std::printf("  sign: %s / %s\n", a.levelScenario->mini.mode.c_str(), warning->item.triggerActions.c_str());
    Check(a.levelScenario->mini.mode == "sign" && warning->item.triggerActions == "위험: 이 앞에서는 소리를 내지 마세요",
          "Warning Sign opens with its own text");
    Check(itemOf(variantAll.at(25).front())->triggerActions == "출구 →", "Direction Sign keeps its own text");
    editor->StopPlay(selection);
    engine->RequestExit();
  }

auto ContentKitTests::OnGui() -> void {
    if (overview && PrototypeMap::active && captureFrame > -1000 && captureFrame < 1000)
      PrototypeMap::active->Advance();
  }

auto ContentKitTests::OnShutdown() noexcept -> void {
    if (editor) {
      editor->StopPlay(selection);
      editor.reset();
    }
    pumpTarget.Shutdown();
    selection.SetWorld(nullptr);
    PrototypeMap::host = nullptr;
  }

const std::vector<ContentKitTests::Variant> ContentKitTests::Variants = {
      {"Doors", "Door"},                   {"Doors", "Door and Key"},
      {"Hiding", "Table Hiding Spot"},     {"Hiding", "Cabinet Hiding Spot"},
      {"Triggers", "Door Switch"},         {"Triggers", "Subtitle Trigger"}, {"Triggers", "Enemy Call Trigger"},
      // 7.. structure
      {"Structure", "Wall 100"},           {"Structure", "Wall 200"},      {"Structure", "Wall 400"},
      {"Structure", "Floor 200"},          {"Structure", "Floor 400"},     {"Structure", "Ramp"},
      {"Structure", "Stairs"},             {"Structure", "Low Furniture"}, {"Structure", "Pillar"},
      // 16.. passages
      {"Passages", "Crawl Hole in Wall"},  {"Passages", "Narrow Gap"},
      // 18.. items
      {"Items", "Small Key"},              {"Items", "Short Lure"},        {"Items", "Long Lure"},
      // 21.. props
      {"Props", "Breakable Vase"},         {"Props", "Breakable Crate"},   {"Props", "Squeaky Board"},
      // 24.. signs
      {"Signs", "Warning Sign"},           {"Signs", "Direction Sign"},
      // 26.. phase 3
      {"Puzzles", "Easy Generator"},       {"Puzzles", "Hard Wiring"},     {"Rooms", "Room with Shutter and Panel"},
      {"Conveyors", "Conveyor 200"},       {"Conveyors", "Conveyor 800"},  {"Sounds", "Radio Static Loop"},
      {"Sounds", "Loud Breakable"},        {"Start", "New Map Starter Set"}};

const std::vector<std::pair<std::size_t, Vector3>> ContentKitTests::VariantSpots = {
      {0, {-1200, 0, 300}}, {2, {-400, 0, 1200}}, {3, {-1000, 0, 1000}},
      {4, {-600, 0, -700}}, {5, {250, 0, 250}},    {6, {300, 0, 950}},
      // Phase 2: a column east of the first area.
      {7, {2200, 0, -2300}},  {8, {2200, 0, -2100}},  {9, {2200, 0, -1900}}, {10, {2200, 0, -1600}},
      {11, {2200, 0, -1200}}, {12, {2200, 0, -600}},  {13, {2200, 0, 0}},     {14, {2200, 0, 400}},
      {15, {2200, 0, 650}},   {16, {2200, 0, 1100}},  {17, {2200, 0, 1700}},  {18, {1700, 0, 0}},
      {19, {1700, 0, 300}},   {20, {1700, 0, 600}},   {21, {1700, 0, 900}},   {22, {1700, 0, 1200}},
      {23, {1700, 0, 1500}},  {24, {1700, 0, 1800}},  {25, {1700, 0, 2100}},
      // Phase 3 (the room set and the starter set are dropped apart).
      {26, {1000, 0, -2300}}, {27, {1300, 0, -2400}}, {29, {-2300, 0, -2300}}, {30, {-1500, 0, 1700}},
      {31, {-1500, 0, -2300}}, {32, {-1200, 0, -2300}}};

const std::vector<std::string> ContentKitTests::Drops ={"Lure", "Glass Tile", "Pickup", "Crawl Passage", "Shutter", "Switch",
                                                        "Generator Puzzle", "Wiring Puzzle", "Wall"};

const std::vector<std::string> ContentKitTests::Drops2 = {"Block", "Breakable", "Noise Prop", "Sign"};

const std::vector<std::pair<std::string, Vector3>> ContentKitTests::Drops3 = {
      {"Conveyor", {1300, 0, -2000}},   {"Room", {600, 0, -2100}},         {"Security Panel", {1300, 0, -1500}},
      {"Sound Loop", {1300, 0, -1000}}, {"Ambient Sound", {1300, 0, -1300}}};
