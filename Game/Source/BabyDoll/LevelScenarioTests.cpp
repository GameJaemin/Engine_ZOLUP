#include "LevelScenarioTests.h"
#include "HidingAuthoring.h"
#include "TriggerAuthoring.h"
#include "InteractionPromptUi.h"
#include "InteractionVolumeTests.h"
#include "InteractionVolumes.h"
#include "InteractionTrigger.h"
#include "InteractionOverlaps.h"
#include "Component/BoxColliderComponent.h"
#include "V5ItemTests.h"
#include "LureMotionTests.h"
#include "ScenarioStitchActors.h"
#include "GameRig.h"
#include "Engine.h"
#include "CheckpointIO.h"

auto LevelScenarioTests::Check(bool ok, const char *label) -> void {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", label);
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(label);
  }

auto LevelScenarioTests::Rules() -> int {
    RunInteractionVolumeTests();
    V5ItemTests::Rules();
    RunLureMotionTests();
    {
      GameplaySpace route;
      route.baseGroundEnabled=false;
      route.halfWidth=600; route.halfDepth=300; route.navigationCell=20;
      route.groundPatches={{{-600,0,-300},{600,0,300},0,0,0}};
      route.obstacles={{{-10,0,-300},{10,400,300},true,false,0,true,true}};
      const std::vector<Vector3> points{{-400,0,0},{400,0,0},{-200,640,0}};
      auto filtered=ReachableScenarioPatrol(route,{-200,0,0},points,28);
      Check(filtered.size()==1 && filtered[0].x<0,"patrol excludes points beyond a never-opened card door and on other floors");
      route.obstacles[0].enabled=false;
      Check(ReachableScenarioPatrol(route,{-200,0,0},points,28).size()==2,
            "first card unlock makes the connected patrol points eligible again");
    }
    {
      // Prototype.json values are edited in the map's GameRulesComponent.
      PrototypeConfig json;
      Check(LoadPrototypeConfig(json), "Prototype.json loads through the shared field table");
      std::set<std::string> keys;
      bool unique = true;
      for (const auto &rule : ContentAuthoring::Rules())
        unique = keys.insert(rule.key).second && unique;
      Check(unique, "GameRules keys are unique (no value edited in two places)");
      int exposed = 0;
      bool defaultsMatch = true, allListed = true;
      for (const auto &field : PrototypeTuningFields()) {
        if (!field.editorLabel)
          continue;
        ++exposed;
        allListed = keys.contains(field.key) && allListed;
        for (const auto &rule : ContentAuthoring::Rules())
          if (std::string(rule.key) == field.key &&
              std::abs(rule.value - json.*field.member) > 1e-4f) {
            defaultsMatch = false;
            std::printf("  default %s: GameRules %g != Prototype.json %g\n",
                        field.key, rule.value, json.*field.member);
          }
      }
      Check(exposed > 50 && allListed,
            "heart/sound/step/AI/hiding/camera/CCTV/caught values are GameRules fields");
      Check(defaultsMatch,
            "GameRules defaults equal Prototype.json, so older maps play the same");
      GameRulesComponent rules;
      Check(rules.values.at("heartFearRadius") == json.heartFearRadius &&
                rules.values.at("catchDistance1") == 130.f,
            "a new GameRules starts with the JSON value and the 1F catch distance");
      PrototypeConfig bad = json;
      std::string error;
      bad.heartAudible = bad.heartRest;
      Check(!ValidatePrototypeConfig(bad, error) && !error.empty(),
            "an out-of-order heart BPM edit is rejected with a reason");
      Check(ValidatePrototypeConfig(json, error),
            "shipped Prototype.json passes the same validation");
    }
    {
      LevelScenario s;LevelDesign::Shutter sh;sh.closed=true;
      const float normal=s.ShutterBreakDuration(false),generator=s.ShutterBreakDuration(true);
      Check(std::abs(generator-3.2f)<.01f&&std::abs(normal-3.2f)<.01f,"design: generator noise breaks a shutter in 3.2s like other alarms (still tunable per shutter)");
      sh.bash=normal*.5f;
      Check(std::abs(s.ShutterSecondsLeft(sh,true)-generator*.5f)<.01f,"damage and warning timer use the same generator budget");
      Check(std::abs(s.ShutterSecondsLeft(sh,false)-normal*.5f)<.01f,"switching alarm source preserves accumulated shutter damage");
    }
    {
      GameplaySpace room;
      room.obstacles.push_back({{-450,0,-90},{450,100,90},true,false,45});
      HideTableComponent prop;
      prop.authored = true; prop.obstacleIndex = 0;
      prop.authoredExit = {0,0,100};
      auto exits = prop.AvailableExits(room);
      Check(exits.size()==4 && room.IsFree(exits[1],30,120) && exits[1].x>480,
            "large replacement hiding prop computes clearance beyond old 160cm cap");
      prop.authoredExit = {};
      Check(prop.AvailableExits(room).size()==4,
            "unset exit anchor derives nonzero directions from body bounds");
      prop.authoredExit = {0,0,230};
      room.obstacles.push_back({{-600,0,155},{600,200,165}});
      Check(prop.CanEnter({0,0,123},room),
            "oversized authored exit near wall uses closer safe standing point");
      room.obstacles.push_back({{-600,0,-165},{600,200,-155}});
      room.obstacles.push_back({{485,0,-140},{495,200,140}});
      room.obstacles.push_back({{-495,0,-140},{-485,200,140}});
      Check(!prop.CanEnter({0,0,230},room),
            "inaccessible hide point rejects entry through wall without consuming lifetime");
      Check(prop.GetRemainingUses()==1, "failed hiding preflight preserves remaining uses");
      GameplaySpace diagonal;
      diagonal.obstacles = {{{-40,0,-40},{40,100,40},true,false,45},
        {{-20,0,100},{20,200,260}},{{-20,0,-260},{20,200,-100}},
        {{100,0,-20},{260,200,20}},{{-260,0,-20},{-100,200,20}}};
      prop.authoredExit = {0,0,110};
      const Vector3 entry{110,0,110};
      Check(prop.AvailableExits(diagonal).empty() && prop.CanEnter(entry,diagonal),
            "diagonal approach remains usable when four cardinal exits are obstructed");
      prop.Enter(false,entry); Vector3 destination;
      Check(prop.FindExit(0,{},diagonal,destination) && (destination-entry).Length()<.01f,
            "hiding reuses validated actual entry as safe fallback");
      prop.Leave(); prop.exitMask=1;
      Check(!prop.CanEnter(entry,diagonal),
            "directional hiding preserves authored exit restriction");
      prop.exitMask=15;prop.Enter(false,entry);
      diagonal.obstacles.push_back({{60,0,60},{160,200,160}});
      Check(!prop.FindExit(0,{},diagonal,destination),
            "entry fallback rechecks live blockers and never teleports through new geometry");
      GameplaySpace voidFloor;voidFloor.baseGroundEnabled=false;
      Check(!prop.CanEnter(entry,voidFloor),"hiding rejects unsupported ground");
    }
    {
      GameplaySpace corner;
      corner.baseGroundEnabled=false;
      corner.groundPatches.push_back({{-500,0,-300},{300,0,300},0,0,0});
      corner.obstacles.push_back({{-350,0,-15},{-80,100,105}});
      PrototypeConfig tuning;tuning.playerRadius=28;PlayerMoveComponent actor;TraversalComponent crawl;
      crawl.links.push_back({TraversalKind::Crawl,{-50,0,0},{50,0,0},{},100});
      const Vector3 start{-54,0,-25.4f};actor.Reset(start);
      Check(!corner.CanTraverse(start,{-50,0,0},tuning.playerRadius,75),"cabinet fixture covers a tight table corner");
      Check(crawl.CanBegin(0,actor,tuning,&corner) && crawl.Begin(0,actor,tuning,&corner),
            "nearby cabinet aligns safely without precise foot placement");
      Check(corner.CanTraverse(start,actor.GetPosition(),tuning.playerRadius,75),"cabinet alignment is swept and never clips furniture");
      crawl.Reset();actor.Reset({-90,0,0});corner.obstacles={{{-60,0,-100},{-55,100,100}}};
      Check(!crawl.CanBegin(0,actor,tuning,&corner),"cabinet alignment cannot jump through a blocking wall");
    }
    {
      PrototypeConfig tuning;
      tuning.playerRadius = 28;
      GameplaySpace floor;
      floor.baseGroundEnabled = false;
      floor.groundPatches.push_back({{-300, 0, -300}, {300, 0, 300}, 0, 0, 0});
      floor.obstacles.push_back(
          {{-7, 0, -60}, {7, 300, 60}, true, false, 90, false});
      TraversalComponent crawl;
      crawl.links.push_back(
          {TraversalKind::Crawl, {-34, 0, 0}, {50, 0, 0}, {}, 100});
      PlayerMoveComponent actor;
      actor.Reset({62, 0, 0});
      Check(!floor.IsFree(crawl.links[0].start, tuning.playerRadius,
                          tuning.playerHeight),
            "reverse cabinet endpoint reproduces low-volume standing overlap");
      Check(crawl.Begin(0, actor, tuning, &floor),
            "reverse cabinet entry starts normally");
      for (int frame = 0; frame < 600 && crawl.IsActive(); ++frame) {
        PrototypeCommand command;
        if (frame % 36 == 0)
          command.feet.push_back((frame / 36) % 2);
        crawl.Step(command, 1.f / 120, tuning, floor, actor);
      }
      Check(
          !crawl.IsActive() && actor.GetMode() == PlayerMode::Moving &&
              floor.IsFree(actor.GetPosition(), tuning.playerRadius,
                           tuning.playerHeight),
          "reverse cabinet crawls safely clear of low volume before standing");
      Check((actor.GetPosition() - crawl.links[0].start).Length() <=
                tuning.playerRadius,
            "cabinet exit adjustment is bounded by player radius");
      auto state = crawl.CaptureNetwork();
      state.active = 0;
      state.progress = 0;
      state.reverse = true;
      crawl.ApplyNetwork(state);
      actor.Reset({-34, 0, 0});
      actor.SetMode(PlayerMode::Crawling);
      floor.obstacles.push_back({{-100, 0, -100}, {-35, 300, 100}});
      Check(!crawl.Leave(actor, floor, tuning) && crawl.IsActive() &&
                actor.GetMode() == PlayerMode::Crawling,
            "blocked cabinet exit never teleports through a solid wall");
    }
    {
      const Vector3 a{-810,-640,-1060},b{-810,-1280,530};
      Check((BeltPath::Position(a,b,0)-a).Length()<.01f && (BeltPath::Position(a,b,1)-b).Length()<.01f,
            "belt distance curve preserves both authored loading endpoints");
      Check(std::abs(BeltPath::Position(a,b,.03f).y-a.y)<.01f && std::abs(BeltPath::Position(a,b,.97f).y-b.y)<.01f,
            "both belt loading zones stay horizontal");
      Check(std::abs(BeltPath::Position(a,b,100/BeltPath::Length(a,b)).y-a.y)<.01f,
            "belt remains at upper floor height through the loading doorway");
      Check((BeltPath::Position(a,b,.3f)-BeltPath::Position(b,a,.7f)).Length()<.01f,
            "ascending riders follow the exact same belt surface in reverse");
    }
    {
      GameplaySpace open;
      const auto facing = PrototypeMath::Direction(0);
      Check(InteractionAssist::Score(open, {}, facing, {75,30,130}, 200,45).has_value(),
            "30-degree off-center object is usable inside authored range");
      Check(!InteractionAssist::Score(open, {}, facing, {180,30,30}, 200,45),
            "sideways object does not steal interaction");
      Check(!InteractionAssist::Score(open, {}, facing, {0,30,-60}, 200,45),
            "object behind player is rejected");
      Check(!InteractionAssist::Score(open, {}, facing, {0,30,250}, 200,45),
            "interaction remains bounded by authored range");
      Check(InteractionAssist::Score(open, {}, facing, {0,150,170}, 200,45).has_value(),
            "door center height does not shorten horizontal interaction radius");
      Check(!InteractionAssist::Score(open, {}, facing, {0,640,100}, 200,45),
            "interaction cannot cross upper and lower floor heights");
      Check(!InteractionAssist::Score(open, {}, facing, {0,100,-100},200,45,{},Vector3{0,150,-250}),
            "target behind the player is not selected even when the camera sees it");
      Check(InteractionAssist::Score(open, {}, facing, {0,100,20},200,45).has_value(),
            "target right at the player's body is usable whatever the aim");
      Check(!InteractionAssist::Score(open, {}, facing, {0,100,-100},200,45,{},Vector3{0,150,-50}),
            "object behind the viewing camera is not selected");
      open.obstacles.push_back({{-50,0,60},{50,200,70}});
      Check(!InteractionAssist::Score(open, {}, facing, {0,30,130}, 200,45),
            "wall occludes object inside the facing cone");
      Check(InteractionAssist::Score(open, {}, facing, {0,30,65}, 200,45,0).has_value(),
            "selected door surface ignores only its own collider");
    }
    {
      LevelScenario s;s.flags["power"]=true;s.flags["card2"]=true;
      using S=ScenarioInteraction::Status;
      Check(ScenarioInteraction::Evaluate(s,"radio")==S::Ready,"card recovery highlights lure pickup as relevant");
      Check(ScenarioInteraction::Evaluate(s,"generator")==S::Ready,"generator needs only power (design: confinement is advised, not required)");
      Check(ScenarioInteraction::Evaluate(s,"convpanel")==S::NeedGenerator,"belt panel explains elevator power prerequisite");
      Check(ScenarioInteraction::Evaluate(s,"map")==S::Optional,"optional maps are not presented as required actions");
      s.flags["confined"]=true;
      Check(ScenarioInteraction::Evaluate(s,"generator")==S::Ready,"confinement makes generator the relevant device");
      s.flags["elevator.power"]=true;
      Check(ScenarioInteraction::Evaluate(s,"generator")==S::Done&&ScenarioInteraction::Evaluate(s,"convpanel")==S::Ready,"completed generator yields to belt panel guidance");
    }
    {
      GameplaySpace floor;HearingComponent hearing;hearing.SetV4Space(&floor);
      hearing.Emit({0,0,20},1000,SoundKind::Lure,false,0,false,false,1000);
      hearing.Emit({0,0,200},1000,SoundKind::Forced,false,0,false,false,100,StitchState::Suspicious);
      auto heard=hearing.Hear({},0);
      Check(heard&&heard->kind==SoundKind::Forced,"document alarm overrides a still-playing lure");
    }
    PrototypeInputAdapter adapter;
    InputState keys;
    PlayerMoveComponent walker;
    GameplaySpace floor;
    PrototypeConfig tuning;
    tuning.maxSpeed = 400;
    walker.Reset({});
    keys.PressKey(Key::W);
    Check(adapter.Read(keys).command.feet.empty(),
          "W alone is not a foot input in the authored co-op controls");
    keys.ReleaseAllKeys();
    keys.ClearFrameEvents();
    for (int foot : {0, 1, 0, 1}) {
      keys.ClearFrameEvents();
      auto key = foot == 0 ? Key::S : Key::Period;
      keys.PressKey(key);
      auto frame = adapter.Read(keys);
      Check(frame.command.feet == std::vector<int>{foot},
            "hardware S / period maps to the expected foot");
      walker.Step(frame.command, 90, 1.f / 120, tuning, floor, false);
      keys.ReleaseKey(key);
      for (int n = 0; n < 35; ++n)
        walker.Step({}, 90, 1.f / 120, tuning, floor, false);
    }
    Check(walker.GetPosition().x > 100,
          "alternating actual mapped keys moves the player toward the exit");
    keys.ClearFrameEvents();
    keys.PressKey(Key::D);
    Check(adapter.Read(keys, true).command.feet == std::vector<int>{1},
          "single player uses D for the right foot");
    GameplaySpace corner;
    corner.baseGroundEnabled = false;
    corner.groundPatches.push_back({{-100, 0, -100}, {100, 0, 100}, 0, 0, 0});
    corner.obstacles.push_back({{4, 0, 0}, {5, 100, 1}});
    Check(!corner.CanTraverse({-10, 0, 1.5f}, {10, 0, 1.5f}, 1, 120),
          "flat path sweep catches a wall corner between floor samples");
    corner.obstacles = {{{0, 0, 0}, {1, 100, 1}}};
    Check(corner.CanTraverse({-1, 0, 1.9f}, {-.9f, 0, 2}, 1.1f, 120),
          "round character can clear a corner rejected by a square expansion");
    GameplaySpace attach;
    attach.baseGroundEnabled = false;
    attach.halfWidth = attach.halfDepth = 100;
    attach.navigationCell = 20;
    attach.groundPatches.push_back({{-100, 0, -100}, {100, 0, 100}, 0, 0, 0});
    attach.obstacles.push_back({{5, 0, -100}, {6, 320, 100}});
    const auto attached = attach.FindPath({9, 0, 0}, {60, 0, 0}, 1, 120);
    Check(!attached.empty() &&
              attach.CanTraverse({9, 0, 0}, attached.front(), 1, 120),
          "navigation connects origin to a reachable cell rather than across a "
          "wall");
    attach.obstacles[0].navigationDynamic = true;
    Check(attach.FindPath({9, 0, 0}, {-60, 0, 0}, 1, 120).empty(),
          "closed dynamic door blocks cached topology");
    attach.obstacles[0].enabled = false;
    Check(!attach.FindPath({9, 0, 0}, {-60, 0, 0}, 1, 120).empty(),
          "opening door invalidates cached route");
    attach.obstacles[0].enabled = true;
    Check(attach.FindPath({9, 0, 0}, {-60, 0, 0}, 1, 120).empty(),
          "closing door cannot reuse an open-door route");
    GameplaySpace roundDoor;
    roundDoor.baseGroundEnabled = false;
    roundDoor.halfWidth = roundDoor.halfDepth = 10;
    roundDoor.navigationCell = 1;
    roundDoor.groundPatches.push_back({{-10, 0, -10}, {10, 0, 10}, 0, 0, 0});
    roundDoor.obstacles.push_back(
        {{0, 0, 0}, {1, 300, 1}, true, false, 0, true, true});
    Check(!roundDoor.FindPath({-1, 0, 1.9f}, {-5, 0, 5}, 1.1f, 120).empty(),
          "dynamic navigation preserves rounded-corner escape clearance");
    LevelScenario source;
    source.chapter = 2;
    source.stage = 17;
    source.flags["power"] = true;
    source.flags["card2"] = true;
    source.fired.insert("TRG02_01");
    source.shutters["doll.shutter"] = {true, false, 1.2f};
    source.runs.push_back({"test", {"wait|2", "flag|done|1"}, 1, 1, false});
    source.lures.push_back({"radio", 1, .3f, 2, true});
    source.mini.mode = "convpanel";
    source.mini.Start(10);
    LevelScenario restored;
    Check(restored.Decode(source.Encode()), "scenario snapshot decodes");
    Check(restored.Encode() == source.Encode(),
          "scenario state, running sequence, lure and random wiring roundtrip "
          "exactly");
    Check(!restored.Decode("{}"), "malformed scenario snapshot rejected");
    Check(restored.flags["power"], "failed decode preserves existing state");
    LevelDesign::MiniGame m;
    Check(m.Input(0, 10) == 0 && m.running && m.index == 0,
          "first foot starts and does not fill an answer");
    for (int i = 0; i < 3; ++i) {
      if (!m.running)
        m.Start(10);
      int result = m.Input(1 - m.colors[m.permutation[m.index]], 10);
      Check(result == (i == 2 ? -2 : -1),
            "third wrong answer produces alarm and resets count");
    }
    m.Start(10);
    for (int i = 0; i < 5; ++i) {
      int result = m.Input(m.colors[m.permutation[m.index]], 10);
      Check(result == (i == 4 ? 1 : 0),
            "five traced colors solve the belt puzzle");
    }
    m = {};
    m.marker = .5f;
    m.target = .5f;
    for (int i = 0; i < 5; ++i) {
      m.marker = m.target;
      Check(m.Press(), "generator accepts correctly timed input");
    }
    Check(m.successes == 5, "five timings fill the generator");
    return 0;
  }

auto LevelScenarioTests::OnInitialize(Engine &e) -> bool {
    engine = &e;
    PrototypeMap::host = &e;
    edit = &e.CreateWorldContext();
    play = &e.CreateWorldContext();
    editor = std::make_unique<EditorWorldSession>(*edit, *play, undoRedo, selection);
    auto hidden = std::make_unique<EditorViewport>(selection, visibility, 0);
    hidden->SetWorldContext(play);
    e.AddViewport(std::move(hidden));
    Check(target.Initialize(L"BabyDoll.LevelScenario.Tests", 1280, 720),
          "render target");
    auto viewport = std::make_unique<PrototypeMapViewport>();
    viewport->SetRenderTarget(&target);
    e.AddViewport(std::move(viewport));
    std::filesystem::path path;
    Check(Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json",
                                 path),
          "scenario map path");
    Check(editor->OpenLevel(path, selection),
          "stock editor loads authored 1F and B1F map");
    if (beforePlay)
      beforePlay(*edit->GetWorld()); // edits made in the editor before Play
    Check(editor->StartPlay(selection),
          "stock editor clones scenario map for Play");
    return true;
  }

auto LevelScenarioTests::OnUpdate(const InputState &, float) -> void {
    if (done)
      return;
    auto *c = PrototypeMap::active;
    if (!c)
      return;
    c->Prepare();
    if (!c->IsReady())
      throw std::runtime_error("Scenario Play initialization failed");
    auto &a = *c->GetSession();
    auto &s = *a.levelScenario;
    if (floorsOnly) {
      CheckFloors(a);
      done=true;
      engine->RequestExit();
      return;
    }
    if (captureFrame == 0) {
      // Starting Play queues the start event. Run it before checking the
      // intro camera, as the start button does in an interactive session.
      PrototypeCommand start;
      a.StepScenario(start, 1.f / 120);
      Check(s.cut > 0 && s.cameraID == "player.start",
            "start event activates the authored intro camera before capture");
    }
    a.paused = true;
    if (captureFrame < 12) {
      ++captureFrame;
      a.Present(1);
      a.PresentScenarioCamera();
      if (captureFrame == 6) {
        Hakko::DataHub::RTB_ReadbackTexture request{};
        request.texId = c->GetRenderTarget().FindTextureID();
        Hakko::DataHub::SendRTB(request);
      }
      for (auto &result : Hakko::DataHub::ReadbackResultList)
        if (result.texId == c->GetRenderTarget().FindTextureID() &&
            result.rawData.size() == 1280 * 720 * 4) {
          std::filesystem::path out;
          Paths::GetAbsolutePath("Intermediate/LevelScenario_Start.rgba", out);
          std::ofstream f(out, std::ios::binary);
          f.write(reinterpret_cast<const char *>(result.rawData.data()),
                  result.rawData.size());
          imageWritten = true;
        }
      return;
    }
    Check(imageWritten, "authored level renders through native SceneCapture2D");
    const auto cameraPosition = a.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
    const auto playerPosition = a.player->GetPosition();
    const float startCameraDistance = (cameraPosition - (playerPosition + Vector3{0, 160, 0})).Length();
    std::printf("  intro camera world (%.1f %.1f %.1f), player (%.1f %.1f %.1f), clearance %.1f cm\n",
                cameraPosition.x, cameraPosition.y, cameraPosition.z,
                playerPosition.x, playerPosition.y, playerPosition.z, startCameraDistance);
    Check(startCameraDistance > 100,
          "start camera keeps clear of storage shelves and player");
    Check(a.levelScenarioEnabled && !a.v4 &&
              a.contentScene->document.independent,
          "scenario uses independent native map and existing game session");
    Check(a.audio.GetCueCount() >= 20,
          "audio catalog loads including radio loops and door knock");
    V5ItemTests::Check(a);
    auto *cabinet = s.Find("L1:e7l2ooiqoed2e");
    auto center = cabinet->transform.position;
    center.y = 0;
    Check(!a.space.IsFree(center, a.config.playerRadius, a.config.playerHeight),
          "cabinet cannot be bypassed by ordinary walking");
    { // Crawl entry box: up close or a step back, looking into the opening.
      const auto keep = a.player->GetPosition();
      const bool wasPaused = a.paused;
      a.paused = false; // the start screen turns the view toward the player
      int inside = 0, insideOk = 0, away = 0, awayOk = 0;
      for (std::size_t n = 0; n < a.traversal->links.size(); ++n) {
        const auto &link = a.traversal->links[n];
        if (link.kind != TraversalKind::Crawl || std::abs(link.start.y) > 1) continue;
        const ContentItem *trigger = nullptr;
        for (const auto &b : a.contentScene->gameplay)
          if (b.traversal == int(n)) trigger = &b.item;
        if (!trigger) continue;
        {
          const auto placed = a.contentScene->placedRoots.find(trigger->id);
          auto *object = placed == a.contentScene->placedRoots.end() ? nullptr : a.world->FindGameObject(placed->second);
          const auto *collider = object ? InteractionTrigger::Find(*object) : nullptr;
          Check(collider && InteractionTrigger::IsPlayTrigger(*collider) &&
                    (collider->GetLocalHalfExtents() - trigger->interactionBoxHalf).Length() < .01f,
                "placed passage reach is its engine BoxCollider trigger (Pawn overlap)");
        }
        auto axis = link.end - link.start;
        axis.y = 0;
        axis = axis / (std::max)(axis.Length(), .001f);
        for (bool back : {false, true}) {
          const Vector3 dir = back ? axis * -1.f : axis;
          const Vector3 side{-dir.z, 0, dir.x};
          for (float out : {-5.f, 10.f, 40.f})
            for (float lateral : {-25.f, 0.f, 25.f}) {
              const auto spot = (back ? link.end : link.start) - dir * out + side * lateral;
              if (!a.space.IsFree(spot, a.config.playerRadius, a.config.playerHeight) ||
                  !InteractionVolumes::Contains(*trigger, spot))
                continue;
              a.player->Teleport(spot);
              // The passage reach is an engine trigger: its overlap arrives
              // with the following physics steps, as in play.
              for (int step = 0; step < 2; ++step) {
                a.interactionOverlaps->Synchronize(a.player->GetPosition());
                a.scenarioOverlaps->MovePlayer(a.player->GetPosition());
                if (!a.world->GetPhysicsScene().Update(1.f / 120))
                  Check(false, "engine overlap physics tick");
              }
              for (bool lookAway : {false, true}) {
                const Vector3 d = lookAway ? dir * -1.f : dir;
                a.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, 20);
                a.Present(1.f / 60);
                const auto sel = a.SelectInteraction();
                const bool picked = sel.kind == BabyDollApplication::InteractionKind::Traversal && sel.index == int(n);
                if (lookAway) {
                  ++away;
                  // Looking back the way the player came never offers the
                  // passage, though the player may still enter it after turning.
                  awayOk += !picked && a.traversal->CanBegin(int(n),*a.player,a.config,&a.space);
                }
                else {
                  ++inside; insideOk += picked;
                  if (!picked)
                    std::printf("  crawl zone miss link %zu end %d out %.0f lateral %.0f -> kind %d\n", n, int(back), out, lateral, int(sel.kind));
                }
              }
            }
        }
      }
      a.player->Teleport(keep);
      a.paused = wasPaused;
      Check(inside > 20 && insideOk == inside,
            "crawl opening is selected inside its trigger box when looking along it, even pressed against it");
      Check(away > 20 && awayOk == away, "crawl opening is not offered while looking back, yet stays enterable");
    }
    {
      // Hiding spots: the reach is the engine trigger on the placement, sized
      // like the former automatic reach (entry side + table + 150cm).
      int hidingChecked = 0, hidingOk = 0;
      for (const auto &b : a.contentScene->gameplay) {
        if (b.item.behavior != ContentBehavior::Hiding || !b.item.enabled) continue;
        ++hidingChecked;
        const auto placed = a.contentScene->placedRoots.find(b.item.id);
        auto *object = placed == a.contentScene->placedRoots.end() ? nullptr : a.world->FindGameObject(placed->second);
        const auto *collider = object ? InteractionTrigger::Find(*object) : nullptr;
        auto automatic = b.item;
        automatic.interactionBoxHalf = {};
        const auto expected = InteractionVolumes::Boxes(automatic).front();
        const bool ok = collider && InteractionTrigger::IsPlayTrigger(*collider) &&
                        (collider->GetLocalCenter() - expected.center).Length() < .01f &&
                        (collider->GetLocalHalfExtents() - expected.half).Length() < .01f;
        hidingOk += ok;
        if (!ok)
          std::printf("  hiding trigger mismatch %s\n", b.item.name.c_str());
      }
      Check(hidingChecked >= 10 && hidingOk == hidingChecked,
            "placed hiding spots carry an engine trigger sized like their former reach");
      // Only triggers near the player hold a physics body.
      a.interactionOverlaps->Synchronize(a.player->GetPosition());
      int triggers = 0, bodies = 0, farBodies = 0;
      const Vector3 at = a.player->GetPosition();
      for (const auto &o : a.world->GetGameObjects())
        if (InteractionTrigger::IsTriggerObject(*o)) {
          const auto *box = o->GetComponent<BoxColliderComponent>();
          ++triggers;
          if (!box->HasStaticBody()) continue;
          ++bodies;
          // Within the box plus 2m (the switch-on margin), in placement-local cm.
          const auto world = o->GetComponent<TransformComponent>()->GetWorldTransform();
          Matrix4x4 inverse;
          const Vector3 local = world.ToMatrix().GetAffineInverse(inverse)
                                    ? inverse.TransformPoint(at) - box->GetLocalCenter()
                                    : Vector3{1e9f, 0, 0};
          const Vector3 h = box->GetLocalHalfExtents();
          if (std::abs(local.x) > h.x + 201 || std::abs(local.y) > h.y + 201 || std::abs(local.z) > h.z + 201)
            { ++farBodies; std::printf("  far trigger with a body: %s\n", o->GetName().c_str()); }
        }
      std::printf("  interaction triggers %d, with a physics body %d, far with a body %d\n", triggers, bodies, farBodies);
      Check(triggers >= 20 && bodies < triggers / 2 && farBodies == 0,
            "only interaction triggers near the player hold a physics body");
    }
    const auto visibleMesh = [&](const std::string &id) {
      auto found = a.scenarioVisualCache.find(id);
      if (found == a.scenarioVisualCache.end())
        return false;
      for (auto &[object, original] : found->second.meshes)
        if (auto *node = a.world->FindGameObject(object))
          if (auto *mesh = node->GetComponent<StaticMeshComponent>();
              mesh && mesh->GetStaticMesh())
            return true;
      return false;
    };
    Check(visibleMesh("toilet.m") && !visibleMesh("L2:connector"),
          "1F submits visible doors while inactive B1F meshes are detached");
    Check(s.authored.size() > 350,
          "source rooms, props and editable triggers imported");
    Check(!a.monsterPlaced, "1F creature hidden before pamphlet closes");
    // Validate source geometry separately from quest locks, using real floors.
    {
      GameplaySpace routeSpace = a.space;
      routeSpace.halfWidth = 2200;
      routeSpace.halfDepth = 1800;
      for (auto &b : a.contentScene->gameplay)
        if (b.door || b.item.designID == "barricade" ||
            b.item.designID == "break.table")
          if (b.obstacle < routeSpace.obstacles.size())
            routeSpace.obstacles[b.obstacle].enabled = false;
      bool cabinetsClear = true;
      for (std::size_t n = 0; n < a.traversal->links.size(); ++n) {
        const auto &link = a.traversal->links[n];
        if (link.kind != TraversalKind::Crawl || std::abs(link.start.y) > 1)
          continue;
        auto axis = link.end - link.start;
        axis = axis / (std::max)(axis.Length(), .001f);
        const Vector3 side{-axis.z, 0, axis.x};
        int coverage[2] = {};
        for (bool back : {false, true})
          for (float outside : {0.f, 12.f, 28.f, 50.f})
            for (float lateral : {-70.f, -40.f, 0.f, 40.f, 70.f}) {
              const auto entry = (back ? link.end : link.start) +
                                 axis * (back ? outside : -outside) +
                                 side * lateral;
              if (!routeSpace.IsFree(entry, a.config.playerRadius,
                                     a.config.playerHeight))
                continue;
              PlayerMoveComponent actor;
              actor.Reset(entry);
              TraversalComponent crawl;
              crawl.links.push_back(link);
              bool began = crawl.Begin(0, actor, a.config, &routeSpace);
              if (!began || crawl.CaptureNetwork().reverse != back)
                continue; // A furniture corner can legitimately reject entry.
              ++coverage[int(back)];
              for (int frame = 0; began && crawl.IsActive() && frame < 600;
                   ++frame) {
                PrototypeCommand command;
                if (frame % 36 == 0)
                  command.feet.push_back((frame / 36) % 2);
                crawl.Step(command, 1.f / 120, a.config, routeSpace, actor);
              }
              if (crawl.IsActive() ||
                  !routeSpace.IsFree(actor.GetPosition(), a.config.playerRadius,
                                     a.config.playerHeight)) {
                const auto state = crawl.CaptureNetwork();
                auto p = actor.GetPosition();
                std::printf(
                    "CABINET BLOCK link %zu reverse %d offset %.1f began %d "
                    "progress %.4f p %.1f %.1f %.1f stand28 %d stand30 %d\n",
                    n, int(back), lateral, int(began), state.progress, p.x, p.y,
                    p.z, int(routeSpace.IsFree(p, 28, 120)),
                    int(routeSpace.IsFree(p, 30, 120)));
                cabinetsClear = false;
              }
            }
        std::printf("CABINET COVERAGE link %zu forward %d reverse %d\n", n,
                    coverage[0], coverage[1]);
        if (!coverage[0] || !coverage[1])
          for (auto p : {link.start, link.end}) {
            std::printf("CABINET END %.1f %.1f %.1f low %d stand %d\n", p.x,
                        p.y, p.z,
                        int(routeSpace.IsFree(p, a.config.playerRadius, 75)),
                        int(routeSpace.IsFree(p, a.config.playerRadius, 120)));
            for (std::size_t k = 0; k < routeSpace.obstacles.size(); ++k) {
              auto &o = routeSpace.obstacles[k];
              float dx = p.x - std::clamp(p.x, o.minimum.x, o.maximum.x),
                    dz = p.z - std::clamp(p.z, o.minimum.z, o.maximum.z);
              if (o.enabled && !o.groundOnly && o.passHeight < 75 &&
                  p.y < o.maximum.y && p.y + 75 > o.minimum.y &&
                  dx * dx + dz * dz < 28 * 28)
                std::printf(
                    "CABINET OBSTACLE %zu %.1f %.1f %.1f -> %.1f %.1f %.1f\n",
                    k, o.minimum.x, o.minimum.y, o.minimum.z, o.maximum.x,
                    o.maximum.y, o.maximum.z);
            }
          }
        cabinetsClear = cabinetsClear && coverage[0] > 0 && coverage[1] > 0;
      }
      Check(cabinetsClear,
            "all 1F cabinet links complete both ways from off-center entries");
      Check(
          routeSpace.CanTraverse({-603, -1280, 0}, {-603, -1280, 200}, 28, 296),
          "open warehouse entrance admits full creature height");
      // The previous hall desk spanned the entire display-store doorway.
      const Vector3 inside{492.5f,-1280,300},outside{492.5f,-1280,-348}; // FX(95), FZ(-220) after --spread-b1
      Check(routeSpace.CanTraverse(inside,outside,a.config.playerRadius,a.config.playerHeight),"display-store door has a clear full-height straight exit aisle");
      PlayerMoveComponent walker;walker.Reset(inside);
      for(int frame=0;frame<600&&walker.GetPosition().z>outside.z;++frame){PrototypeCommand command;if(frame%24==0)command.feet.push_back((frame/24)%2);walker.Step(command,180,1.f/120,a.config,routeSpace,false);}
      Check(walker.GetPosition().z<=outside.z,"normal alternating feet walk through display-store door into hall");
      walker.Reset(walker.GetPosition());
      for(int frame=0;frame<600&&walker.GetPosition().z<inside.z;++frame){PrototypeCommand command;if(frame%24==0)command.feet.push_back((frame/24)%2);walker.Step(command,0,1.f/120,a.config,routeSpace,false);}
      Check(walker.GetPosition().z>=inside.z,"normal alternating feet return through display-store door");
      auto blocked=routeSpace;auto *displayDoor=a.ScenarioBinding("L2:0vjzctb9mrbl8");blocked.obstacles[displayDoor->obstacle].enabled=true;
      Check(!blocked.CanTraverse(inside,outside,a.config.playerRadius,a.config.playerHeight),"closed display door still blocks movement normally");
      Check(a.ScenarioBinding("L2:eve67czrnqrla")->table>=0,"relocated hall desk retains authored hiding behaviour");
      for(const auto &[id,shutter]:s.shutters){auto *door=s.Find(id);Check(door&&!door->triggerTarget.empty()&&s.Find(door->triggerTarget),"fire shutter has an editable owning-room reference");}

      const auto reachable = [&](Vector3 start, const char *id, float floor) {
        const auto *target = s.Find(id);
        Check(target != nullptr, "route target exists");
        auto goal = target->transform.position;
        goal.y = floor;
        auto path = routeSpace.FindPath(start, goal, a.config.playerRadius,
                                        a.config.playerHeight);
        const bool ok = !path.empty() && (path.back() - goal).Length() <=
                                             target->interactionRadius + 20;
        if (!ok)
          std::printf("Unreachable authored route: %s\n", id);
        Check(ok, id);
        return path.back();
      };
      auto p = reachable(a.player->GetPosition(), "TRG01_02", 0);
      p = reachable(p, "pamphlet", 0);
      p = reachable(p, "toilet.m", 0);
      p = reachable(p, "L1:nkdmkvfuzi481", 0);
      p = reachable(p, "staff.lever", 0);
      reachable(p, "stairs.door", 0);
      p = s.Find("b1.landing")->transform.position;
      p = reachable(p, "connector.slot", -1280);
      p = reachable(p, "shutter.panel", -1280);
      p = reachable(p, "generator", -1280);
      reachable(p, "belt.panel", -1280);
    }
    const auto tick = [&](float seconds) {
      for (int i = 0; i < int(seconds * 120) + 1; ++i) {
        PrototypeCommand cmd;
        a.scenarioOverlaps->MovePlayer(a.player->GetPosition());
        if (!a.world->GetPhysicsScene().Update(1.f / 120))
          Check(false, "engine overlap physics tick");
        a.StepScenario(cmd, 1.f / 120);
      }
    };
    tick(9.2f);
    Check(s.fired.contains("TRG01_01") && s.cut <= 0,
          "nine second intro finishes once");
    {
      int audited = 0;
      for (const auto &binding : a.contentScene->gameplay) {
        if (binding.table < 0) continue;
        auto *prop = a.tables[binding.table];
        auto exits = prop->AvailableExits(a.space,a.config.playerRadius,a.config.playerHeight);
        for (const auto &entry : exits) {
          Check(prop->CanEnter(entry,a.space,a.config.playerRadius,a.config.playerHeight),
                "authored hiding prop has a swept roundtrip from each offered exit");
          prop->Enter(false,entry);Vector3 destination;
          Check(prop->FindExit(0,{},a.space,destination,false,a.config.playerRadius,a.config.playerHeight)
                && a.space.IsFree(destination,a.config.playerRadius,a.config.playerHeight),
                "authored hiding prop exits outside its own body at standing height");
          prop->Leave();++audited;
        }
      }
      Check(audited>=30,"hiding audit covers both floors and rotated rectangular props");
      auto *binding = a.ScenarioBinding("L1:lv7ns26lrwbqc");
      Check(binding && binding->table>=0,"staff room dining table bound");
      auto *prop=a.tables[binding->table];
      const auto entry=prop->AvailableExits(a.space,a.config.playerRadius,a.config.playerHeight).front();
      const auto uses=prop->GetRemainingUses();
      a.player->Teleport(entry);
      a.space.obstacles.push_back({prop->center-Vector3{10,0,10},prop->center+Vector3{10,200,10}});
      a.Interact(binding->table);
      Check(a.player->GetMode()==PlayerMode::Moving && a.occupiedTable<0 && prop->GetRemainingUses()==uses,
            "blocked hiding entry keeps player moving and preserves lifetime");
      a.space.obstacles.pop_back();
      a.player->Teleport(entry);a.Interact(binding->table);
      Check(a.player->GetMode()==PlayerMode::Hidden,"staff room table accepts safe entry");
      auto before=a.brain->Capture();auto attack=before;
      attack.action=StitchAction::Smashing;a.brain->Restore(attack);
      s.scriptMonster=true;
      Check(!a.IsOccupiedTableBeingSmashed(),"scripted attack animation never locks unrelated hiding component");
      a.Simulate({},1.f/120);
      Check(a.player->GetMode()==PlayerMode::Exiting,
            "releasing hiding input in staff room exits even while unrelated script is smashing");
      for(int i=0;i<180 && a.player->GetMode()==PlayerMode::Exiting;++i)a.Simulate({},1.f/120);
      Check(a.player->GetMode()==PlayerMode::Moving && a.occupiedTable<0 &&
            a.space.IsFree(a.player->GetPosition(),a.config.playerRadius,a.config.playerHeight),
            "staff room exit completes and restores movement with clear standing body");
      const auto lifetime=prop->Capture();
      prop->Enter(true,entry);prop->Enter(true,entry);
      a.occupiedTable=binding->table;s.scriptMonster=false;a.aiEnabled=true;
      attack.movement.Reset(prop->center,0);a.brain->Restore(attack);
      Check(a.IsOccupiedTableBeingSmashed(),"real occupied breakable table smash still locks until impact");
      attack.movement.Reset(prop->center+Vector3{1000,0,0},0);a.brain->Restore(attack);
      Check(!a.IsOccupiedTableBeingSmashed(),"distant smashing animation does not lock current hiding prop");
      prop->Restore(lifetime);a.occupiedTable=-1;
      a.brain->Restore(before);s.scriptMonster=false;
      CheckTableSmashStages(a,"L1:lv7ns26lrwbqc");s.scriptMonster=false;
      a.RestoreCheckpoint();tick(9.2f);
    }
    {
      // Reproduce the user's first-room question with actual mapped foot keys,
      // the saved spawn, live collisions and the already-open source curtain.
      const auto *curtain = s.Find("L1:ul10we2moal6m");
      Check(curtain != nullptr, "starting curtain is authored");
      InputState hardware;
      for (int frame = 0; frame < 480 && !s.fired.contains("TRG01_02");
           ++frame) {
        hardware.ClearFrameEvents();
        hardware.ReleaseAllKeys();
        if (frame % 36 == 0) {
          const auto key = (frame / 36) % 2 ? Key::Period : Key::S;
          hardware.PressKey(key);
        }
        auto command = a.inputAdapter.Read(hardware).command;
        const auto d = curtain->transform.position + Vector3{75, 0, 0} -
                       a.player->GetPosition();
        a.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, 12);
        if (!a.world->GetPhysicsScene().Update(1.f / 120))
          Check(false, "walking overlap physics tick");
        a.Simulate(command, 1.f / 120);
      }
      Check(s.fired.contains("TRG01_02"),
            "mapped S / period input walks from the saved spawn through the "
            "open curtain");
      a.RestoreCheckpoint();
    }
    {
      // A checkpoint saved with Stitch shut in the control room by mistake must
      // not keep him there after a death. The intended doll-room confinement stays.
      const auto original = a.checkpoint;
      const auto saved = s;
      const auto *control = s.Find("control.room");
      Check(control && a.ScenarioBinding("L2:k32b7y9emqtde") && a.ScenarioBinding("doll.shutter"),
            "control room and its shutter are authored");
      if (control) {
        s.chapter = 2;
        s.flags["confined"] = true;
        s.shutters["L2:k32b7y9emqtde"].closed = true;
        s.shutters["doll.shutter"].closed = true;
        a.brain->Reset(control->transform.position);
        a.SaveCheckpoint(false);
        a.RestoreCheckpoint();
        Check(!s.shutters["L2:k32b7y9emqtde"].closed && s.shutters["doll.shutter"].closed,
              "restore opens an accidental shutter but keeps the intended doll-room confinement");
        Check(!a.ScenarioContains(*control, a.brain->GetPosition()),
              "Stitch saved inside a wrongly shut room restarts outside it");
        s.flags["confined"] = false;
        s.shutters["doll.shutter"].closed = true;
        a.SaveCheckpoint(false);
        a.RestoreCheckpoint();
        Check(!s.shutters["doll.shutter"].closed, "doll shutter without confinement also reopens");
      }
      s = saved;
      a.checkpoint = original;
      a.RestoreCheckpoint();
    }
    {
      // B1 death loop: the master card saves a checkpoint where the player
      // stands; when Stitch catches the player there he must not restart
      // beside the respawn, still chasing.
      const auto original = a.checkpoint;
      const auto saved = s;
      const bool placed = a.monsterPlaced;
      const auto *b1 = s.Find("b1.start");
      Check(b1 != nullptr, "B1 start marker is authored");
      if (b1) {
        s.chapter = 2;
        s.flags["card2"] = true;
        a.player->Teleport(b1->transform.position);
        a.SaveCheckpoint(false);
        Check(a.checkpoint.valid, "B1 checkpoint saved at the player");
        a.monsterPlaced = true;
        a.brain->Reset(b1->transform.position + Vector3{90, 0, 0});
        a.brain->ChangeState(StitchState::Chase);
        a.RestoreCheckpoint();
        const float clearance = (std::max)(a.config.heartFearRadius, a.config.catchDistance + a.config.chaseSpeed * 2.0f);
        const float gap = PrototypeMath::Distance(a.brain->GetPosition(), a.player->GetPosition());
        std::printf("  B1 restart: Stitch %.0f cm from the respawn (needs %.0f)\n", gap, clearance);
        Check(gap >= clearance, "after a B1 death Stitch restarts out of reach of the respawn");
        Check(a.brain->GetState() == StitchState::Patrol, "after a death Stitch restarts patrolling, not chasing");
      }
      a.monsterPlaced = placed;
      s = saved;
      a.checkpoint = original;
      a.RestoreCheckpoint();
    }
    Check(a.ScenarioBinding("pamphlet") && a.ScenarioBinding("staff.door"),
          "source pamphlet and staff door bound by design IDs");
    auto *tutorial = a.ScenarioBinding("L1:nkdmkvfuzi481");
    Check(tutorial && a.tables[tutorial->table]->entrySideOnly &&
              a.tables[tutorial->table]->exitMask == 1,
          "tutorial table preserves left entry and right exit");
    Check(std::count_if(a.contentScene->gameplay.begin(),
                        a.contentScene->gameplay.end(),
                        [](auto &b) {
                          return b.item.behavior == ContentBehavior::GlassTile;
                        }) == 5,
          "five source B1F glass tiles reuse existing sound behavior");
    // A door opened by a card reader is never itself interactable; the reader is.
    if (auto *cargoDoor = a.ScenarioBinding("cargo.door")) {
      Check(cargoDoor->door && ContentInteractionDelegated(*a.contentScene, *cargoDoor),
            "cargo elevator door defers interaction to its card reader");
      Check(!ContentInteractionDelegated(*a.contentScene, *a.ScenarioBinding("toilet.f")),
            "an ordinary door stays interactable");
      // The interaction point follows the swinging leaf, not the frame.
      const auto doorState = cargoDoor->door->state;
      cargoDoor->door->Restore({false, false, 0});
      const auto viewer = cargoDoor->item.transform.position + Vector3{0, 0, 150};
      const auto closedPoint = ContentInteractionPoint(*cargoDoor, viewer);
      cargoDoor->door->Restore({false, true, 1});
      const auto openPoint = ContentInteractionPoint(*cargoDoor, viewer);
      cargoDoor->door->Restore(doorState);
      Check(cargoDoor->item.openOffset.Length() < 1 ||
                (closedPoint - openPoint).Length() > 1,
            "door interaction point moves with the opened leaf");
    } else
      Check(false, "cargo elevator door bound");
    // Door unlock condition: an Inspector field on any door. Toilets ship
    // without one; here it is set to "pamphlet read" to prove the rule.
    auto *gatedDoor = a.ScenarioBinding("toilet.f");
    Check(gatedDoor && gatedDoor->door, "female toilet door bound");
    const auto gatedState = gatedDoor->door->state;
    gatedDoor->item.unlockCondition = "fired:TRG01_04";
    gatedDoor->door->Restore({false, false, 0});
    tick(.02f);
    Check(gatedDoor->door->state.locked, "unmet unlock condition locks the door");
    a.UseScenarioInteraction(*gatedDoor);
    Check(!gatedDoor->door->state.targetOpen, "player cannot open a door before its unlock condition");
    a.brain->ChangeState(StitchState::Patrol);
    Check(!a.UseScenarioDoor(*gatedDoor, 1.f / 120) && !gatedDoor->door->state.targetOpen,
          "Stitch cannot open a condition-locked door either");
    a.UseScenarioInteraction(*a.ScenarioBinding("pamphlet"));
    Check(s.readID == "pamphlet", "actual pamphlet opens");
    s.intents.push_back("close");
    tick(.1f);
    Check(s.fired.contains("TRG01_04") && s.visible,
          "pamphlet close spawns Stitch through event");
    Check(!gatedDoor->door->state.locked && s.Flag("unlocked:toilet.f"),
          "door unlocks once its condition holds");
    s.fired.erase("TRG01_04");
    tick(.02f);
    Check(!gatedDoor->door->state.locked, "an unlocked door stays unlocked for good");
    s.fired.insert("TRG01_04");
    gatedDoor->item.unlockCondition.clear();
    gatedDoor->door->Restore(gatedState);
    // Run the authored elevator-to-radio movement, not a synthetic state jump.
    tick(11.1f);
    Check(s.Flag("radio.attack"),
          "eleven-second cinematic finishes with the radio attack armed");
    tick(13.9f);
    Check(!s.moving && !s.Flag("movement.failed"),
          "scripted creature arrives at the radio");
    Check(s.Flag("radio.attack"),
          "arrival sequence enters radio-only attack mode");
    a.player->Teleport(s.Find("TRG01_05")->transform.position);
    tick(.1f);
    Check(s.fired.contains("TRG01_05") && s.forceHeart,
          "toilet approach breaks radio and forces chase heartbeat");
    a.brain->ChangeState(StitchState::Chase);
    auto *door = a.ScenarioBinding("toilet.m");
    door->door->Restore({false, true, 1});
    a.UseScenarioInteraction(*door);
    a.brain->Reset(s.knockPoint);
    tick(.1f);
    Check(s.fired.contains("TRG01_07") && !s.fired.contains("TRG01_06"),
          "toilet close branches exclusively during pursuit");
    // v5 5.1.3 (2008): the toilet door is a normal door: the 1st knock holds,
    // the 2nd (doorKnockInterval later) breaks it.
    tick(1.7f);
    Check(!door->door->state.targetOpen && door->door->state.knocks == 1,
          "toilet stays shut after the first knock");
    tick(.3f);
    Check(door->door->state.broken && door->destroyed,
          "second knock breaks the toilet door");
    s.knockID.clear();
    s.flags["chase"] = false;
    a.brain->ChangeState(StitchState::Patrol);
    // Rebuild the door for the next branch.
    door->destroyed = false;
    s.flags.erase("broken:toilet.m");
    door->door->Restore({false, true, 1});
    a.StepContentGameplay(0);
    a.UseScenarioInteraction(*door);
    tick(.1f);
    Check(s.fired.contains("TRG01_06") && s.knockID.empty(),
          "closing after losing pursuit selects roar / patrol instead of "
          "knocking");
    Check(a.brain->GetAction() == StitchAction::Roaring,
          "lost-pursuit branch presents the roar before patrol");
    tick(a.config.roarTime + .2f);
    {
      // v5 5.1.3 (2008): the 1F staff passage card door is a keycard door.
      // Until the player unlocks it with the card it holds Stitch even in
      // pursuit (he waits in front of it, then patrols); once unlocked he
      // breaks it on the 10th knock.
      auto *card = a.ScenarioBinding("stairs.door");
      Check(card && card->door && card->door->kind == DoorKind::Keycard &&
                !card->item.monsterCannotOpen &&
                a.ScenarioBinding("staff.door") &&
                a.ScenarioBinding("staff.door")->door->kind == DoorKind::Keycard,
            "1F staff passage and staff room doors are keycard doors in map data");
      if (card && card->door) {
        const auto saved = card->door->state;
        const bool scripted = s.scriptMonster;
        s.scriptMonster = false;
        card->door->Restore({true, false, 0});
        const auto &i = card->item;
        const bool thinX = i.halfExtents.x < i.halfExtents.z;
        const float half = thinX ? i.halfExtents.x : i.halfExtents.z;
        const auto side = [&](float d) {
          Vector3 local{};
          (thinX ? local.x : local.z) = d;
          auto w = i.transform.ToMatrix().TransformPoint(local);
          w.y = i.transform.position.y;
          return w;
        };
        a.player->Teleport(side(-(half + 150)));
        a.brain->Reset(side(half + a.config.monsterRadius + 20));
        a.brain->ChangeState(StitchState::Chase);
        s.flags["chase"] = true;
        Check(!a.UseScenarioDoor(*card, 1.f / 120) && !card->door->state.targetOpen,
              "chasing Stitch cannot open the card door");
        tick(1.f);
        Check(!card->door->state.targetOpen && s.doorWaitID == "stairs.door" &&
                  a.brain->GetState() == StitchState::Chase && !a.deaths,
              "Stitch waits in front of the shut card door");
        tick(s.Tune("cardDoorWaitSeconds", 3));
        Check(!card->door->state.targetOpen &&
                  a.brain->GetState() == StitchState::Patrol &&
                  !s.Flag("chase") && s.doorWaitID.empty(),
              "after the wait he gives up the pursuit and returns to patrol");
        {
          // v5 4.8: beyond the use radius but inside interactShowRadius the
          // prompt is a grey preview; a locked door without its card is grey
          // too, with the card it reads "카드키 사용".
          card->door->Restore({true, false, 0}); // locked, shut
          s.flags["card1"] = false;
          // A free standing spot with a clear view of the door, beyond its use
          // radius but inside the show radius.
          const float floorY = i.transform.position.y - i.halfExtents.y;
          bool spotFound = false;
          for (float d = i.interactionRadius + 30.f;
               d < s.Tune("interactShowRadius", 400) - 20.f && !spotFound; d += 15.f)
            for (int k = 0; k < 24 && !spotFound; ++k) {
              const auto ip = ContentInteractionPoint(*card, a.player->GetPosition());
              Vector3 spot{ip.x + std::sin(k * .2618f) * d, floorY,
                           ip.z + std::cos(k * .2618f) * d};
              if (!a.space.IsFree(spot, a.config.playerRadius, a.config.playerHeight))
                continue;
              if (InteractionVolumes::Contains(i, spot)) { continue; }
              const auto at = ContentInteractionPoint(*card, spot);
              if (Vector3{at.x - spot.x, 0, at.z - spot.z}.Length() <= i.interactionRadius + 10.f)
                continue;
              if (!InteractionAssist::Score(a.space, spot, at - spot, at,
                                            s.Tune("interactShowRadius", 400), 45, card->obstacle))
                continue;
              a.player->Teleport(spot);
              if (a.SelectInteraction().kind != BabyDollApplication::InteractionKind::None) { continue; }
              spotFound = true;
            }
          Check(spotFound, "test spot with a clear view of the card door exists");
          const auto d = ContentInteractionPoint(*card, a.player->GetPosition()) - a.player->GetPosition();
          a.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, 12);
          a.Present(1.f / 60);
          const auto preview = a.SelectInteractionPreview();
          Check(a.SelectInteraction().kind ==
                        BabyDollApplication::InteractionKind::None &&
                    preview.kind == BabyDollApplication::InteractionKind::Authored &&
                    &a.contentScene->gameplay[preview.index] == card,
                "door outside its interaction box shows only as a grey preview");
          bool locked = false;
          Check(a.InteractionActionLabel(preview, locked) == "카드키가 필요하다" && locked,
                "locked card door without the card is a grey, inert prompt");
          s.flags["card1"] = true;
          Check(a.InteractionActionLabel(preview, locked) == "카드키 사용" && !locked,
                "with the card the prompt names the card action");
          s.flags["card1"] = false;
          const auto lureIt = std::find_if(
              a.contentScene->gameplay.begin(), a.contentScene->gameplay.end(),
              [](auto &g) { return g.item.behavior == ContentBehavior::Lure; });
          if (lureIt != a.contentScene->gameplay.end()) {
            BabyDollApplication::InteractionTarget lure{
                BabyDollApplication::InteractionKind::Authored,
                int(lureIt - a.contentScene->gameplay.begin())};
            Check(a.InteractionActionLabel(lure, locked) == "들기" && !locked,
                  "lure prompt uses the fixed action name");
          }
          Check(a.InteractionActionLabel({BabyDollApplication::InteractionKind::Traversal, 0}, locked) ==
                        "통로 들어가기" &&
                    a.InteractionActionLabel({BabyDollApplication::InteractionKind::Table, 0}, locked) == "숨기",
                "passage / table prompts use the fixed action names");
          Check(InteractionPromptUi::LineText(Key::T, "문 닫기") == "[ T ] 문 닫기",
                "prompt line text is key plus action");
        }
        {
          // v5 4.14 SpawnFacing: checkpoint|yaw saves that respawn facing.
          s.saveRequested = true;
          s.saveFacing = 200;
          tick(.05f);
          Check(!s.saveRequested && std::abs(a.checkpoint.facingYaw - 200) < .01f &&
                    s.saveFacing < 0,
                "scenario checkpoint keeps its authored respawn facing");
        }
        {
          // Unlocked once with the card: a pursuer knocks and breaks it on
          // the 10th knock (ReinforcedDoorBreakCount).
          card->door->Restore({false, false, 0});
          Check(!card->door->MonsterCanBreak(), "a never-unlocked keycard door is a wall for Stitch");
          const auto flagsBefore = s.flags;
          s.flags["card1"] = true;
          const auto cardRoot = a.player->GetPosition();
          a.UseScenarioInteraction(*card); // card reader: first unlock
          Check(card->door->state.unlockedOnce && card->door->state.targetOpen,
                "the card unlock counts as the keycard door's first unlock");
          card->door->Use(0); // the player shuts it again
          card->door->Restore({false, false, 0, true, 0, false});
          a.player->Teleport(side(-(half + 150)));
          a.brain->Reset(side(half + a.config.monsterRadius + 12));
          a.brain->ChangeState(StitchState::Chase);
          s.flags["chase"] = true;
          s.knockID.clear();
          Check(a.UseScenarioDoor(*card, 1.f / 120) && s.knockID == "stairs.door",
                "after its first unlock a chasing Stitch knocks on the keycard door");
          const bool god = a.godMode;
          a.godMode = true;
          for (int n = 0; n < 9; ++n) {
            tick(s.Tune("doorKnockInterval", 1));
            a.player->Teleport(side(-(half + 150)));
          }
          tick(.3f);
          Check(card->door->state.knocks == 9 && !card->door->state.broken,
                "an unlocked keycard door holds nine knocks");
          tick(s.Tune("doorKnockInterval", 1));
          Check(card->door->state.broken && card->destroyed && s.knockID.empty(),
                "an unlocked keycard door breaks on the tenth knock");
          a.godMode = god;
          (void)cardRoot;
          card->destroyed = false;
          s.flags = flagsBefore;
          a.StepContentGameplay(0);
        }
        card->door->Restore(saved);
        s.scriptMonster = scripted;
      }
    }
    {
      // v5 5.1.3 (2008): suspicious / chasing Stitch knocks once per
      // doorKnockInterval and breaks a normal door on the 2nd knock (the 1st
      // holds). A broken door is open for good: no mesh, no collision, no
      // prompt, no sound blocking, cannot be closed. The 1F toilet stays
      // closed to him even then (monsterBlocked room). Opening mid-knock is an
      // instant chase. Checkpoints restore the door exactly as saved.
      auto *knock = a.ScenarioBinding("toilet.m");
      Check(knock && knock->door, "male toilet door bound");
      if (knock && knock->door) {
        const auto saved = knock->door->state;
        const auto savedScenario = s;
        const auto savedCheckpoint = a.checkpoint;
        const bool scripted = s.scriptMonster;
        Check(knock->door->kind == DoorKind::Normal &&
                  a.ScenarioDoorBreakKnocks(*knock->door) == 2 &&
                  int(s.Tune("normalDoorBreakCount", 0)) == 2 &&
                  int(s.Tune("reinforcedDoorBreakCount", 0)) == 10 &&
                  std::abs(s.Tune("doorKnockInterval", 0) - 1.f) < .001f &&
                  std::abs(s.Tune("doorOpenTimePatrol", 0) - 1.5f) < .001f,
              "toilet door is a normal door; break counts and timings come from GameRules");
        s.scriptMonster = false;
        s.knockID.clear();
        s.flags["chase"] = false;
        const auto &i = knock->item;
        const bool thinX = i.halfExtents.x < i.halfExtents.z;
        const auto side = [&](float d) {
          Vector3 local{};
          (thinX ? local.x : local.z) = d;
          auto w = i.transform.ToMatrix().TransformPoint(local);
          w.y = i.transform.position.y;
          return w;
        };
        const float half = (thinX ? i.halfExtents.x : i.halfExtents.z) + a.config.monsterRadius + 12;
        // Which side is the toilet: the monsterBlocked room holding a point there.
        const ContentItem *toiletRoom = nullptr;
        float inSign = 1;
        for (float sign : {1.f, -1.f})
          for (const auto &room : a.contentScene->document.items)
            if (!toiletRoom && room.monsterBlocked && a.ScenarioContains(room, side(sign * 80)))
              toiletRoom = &room, inSign = sign;
        Check(toiletRoom != nullptr, "the toilet behind the door is a Stitch no-entry room");
        const Vector3 out = side(-inSign * half), inside = side(inSign * 90);
        const auto fresh = [&] {
          knock->door->Restore({false, false, 0});
          knock->destroyed = false;
          s.flags.erase("broken:toilet.m");
          s.knockID.clear();
          s.knockCount = 0;
          a.StepContentGameplay(0);
        };
        fresh();
        a.player->Teleport(side(-inSign * 400));
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Suspicious);
        const auto intact = (a.SaveCheckpoint(false), a.checkpoint); // door intact here
        Check(a.UseScenarioDoor(*knock, 1.f / 120) && s.knockID == i.designID &&
                  !knock->door->state.targetOpen,
              "suspicious Stitch starts knocking on a shut normal door");
        tick(s.Tune("doorKnockInterval", 1) + .3f);
        Check(!knock->door->state.targetOpen && !knock->door->state.broken &&
                  knock->door->state.knocks == 1 && s.knockID == i.designID,
              "a normal door holds the first knock");
        tick(s.Tune("doorKnockInterval", 1));
        const auto ob = knock->obstacle;
        Check(knock->door->state.broken && knock->destroyed && s.Flag("broken:toilet.m") &&
                  knock->door->IsPassable() && s.knockID.empty() &&
                  a.brain->GetState() == StitchState::Suspicious,
              "the second knock breaks it; an investigating Stitch keeps investigating");
        Check(ob < a.space.obstacles.size() && !a.space.obstacles[ob].enabled,
              "a broken door no longer collides or blocks sound");
        Check(!visibleMesh("toilet.m"), "a broken door's mesh is hidden");
        Check(!knock->door->Use(0) && knock->door->state.targetOpen &&
                  a.UseScenarioInteraction(*knock) && knock->door->state.targetOpen,
              "a broken door cannot be closed again");
        a.player->Teleport(out);
        const auto selection = a.SelectV4Interaction();
        Check(selection.kind != BabyDollApplication::InteractionKind::Authored ||
                  &a.contentScene->gameplay[selection.index] != knock,
              "a broken door offers no interaction prompt");
        // The toilet stays closed to Stitch: he chases the player inside but
        // never steps into the no-entry room.
        a.player->Teleport(inside);
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Chase);
        const bool god = a.godMode;
        a.godMode = true;
        bool entered = false;
        for (int n = 0; n < 6 * 60; ++n) {
          tick(1.f / 60);
          a.player->Teleport(inside);
          entered = entered || a.ScenarioContains(*toiletRoom, a.brain->GetPosition());
        }
        a.godMode = god;
        Check(!entered, "after breaking the toilet door Stitch still cannot enter the toilet");
        // A checkpoint saved after the break keeps the door broken...
        a.player->Teleport(side(-inSign * 400));
        a.brain->Reset(side(-inSign * 600));
        a.brain->ChangeState(StitchState::Patrol);
        a.SaveCheckpoint(false);
        knock->door->Restore({false, false, 0});
        knock->destroyed = false;
        a.RestoreCheckpoint();
        Check(knock->door->state.broken && knock->destroyed && knock->door->state.knocks == 2 &&
                  ob < a.space.obstacles.size() && !a.space.obstacles[ob].enabled &&
                  !visibleMesh("toilet.m"),
              "a checkpoint saved after the break restores the broken door");
        {
          // ...and survives the disk format.
          PrototypeCheckpoint copy;
          Check(DecodePrototypeCheckpoint(EncodePrototypeCheckpoint(a.checkpoint), copy),
                "checkpoint with door state encodes and decodes");
          bool found = false;
          for (const auto &g : copy.gameplay)
            if (g.id == knock->item.id)
              found = g.destroyed && g.door.broken && g.door.knocks == 2 && g.door.targetOpen;
          Check(found, "door kind state (broken, knocks) is written to the checkpoint file");
        }
        // A checkpoint saved before the break brings the intact door back.
        a.checkpoint = intact;
        a.RestoreCheckpoint();
        Check(!knock->door->state.broken && !knock->destroyed && knock->door->state.knocks == 0 &&
                  !knock->door->state.targetOpen && ob < a.space.obstacles.size() &&
                  a.space.obstacles[ob].enabled && visibleMesh("toilet.m"),
              "dying after the break restores the door as saved (intact, shut)");
        s = savedScenario;
        // Mid-knock opening: instant chase.
        fresh();
        s.scriptMonster = false;
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Suspicious);
        a.UseScenarioDoor(*knock, 1.f / 120);
        tick(.5f);
        knock->door->Restore({false, true, 1});
        tick(.05f);
        Check(s.knockID.empty() && a.brain->GetState() == StitchState::Chase,
              "opening the door mid-knock starts the chase at once");
        // A pursuer comes through the broken door chasing.
        fresh();
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Chase);
        a.UseScenarioDoor(*knock, 1.f / 120);
        tick(2 * s.Tune("doorKnockInterval", 1) + .3f);
        Check(knock->door->state.broken && s.knockID.empty() &&
                  a.brain->GetState() == StitchState::Chase,
              "after breaking the door a pursuing Stitch comes through chasing");
        // Patrol does not knock: it opens an unlocked door in doorOpenTimePatrol.
        fresh();
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Patrol);
        Check(a.UseScenarioDoor(*knock, 1.f / 120) && s.knockID.empty() &&
                  knock->door->state.targetOpen && !knock->door->state.broken,
              "patrolling Stitch opens the door instead of knocking");
        // Reinforced door (B1F only; no map door is assigned yet): 10th knock.
        fresh();
        knock->door->kind = DoorKind::Reinforced;
        a.brain->Reset(out);
        a.brain->ChangeState(StitchState::Suspicious);
        a.UseScenarioDoor(*knock, 1.f / 120);
        tick(9 * s.Tune("doorKnockInterval", 1) + .3f);
        Check(knock->door->state.knocks == 9 && !knock->door->state.broken,
              "a reinforced door holds nine knocks");
        tick(s.Tune("doorKnockInterval", 1));
        Check(knock->door->state.broken && s.knockID.empty(),
              "a reinforced door breaks on the tenth knock");
        knock->door->kind = DoorKind::Normal;
        fresh();
        knock->door->Restore(saved);
        a.StepContentGameplay(0);
        a.checkpoint = savedCheckpoint;
        s = savedScenario;
        s.scriptMonster = scripted;
      }
    }
    {
      // v5 4.8 / 5.5: radio lines are typed above the radio; the elevator
      // event shatters the hall lights for good.
      Check(s.fired.contains("TRG01_03") && s.radioSayID == "radio.target" &&
                s.radioSay.find("해피") == 0,
            "TRG01_03 radio line is a radio subtitle");
      Check(s.fired.contains("TRG01_04") && s.Flag("lightsout:TRG01_04:1200"),
            "TRG01_04 breaks the hall lights");
      const auto hall = s.Find("TRG01_04")->transform.position;
      Check(a.ScenarioLightBroken(hall + Vector3{300, 250, 0}) &&
                !a.ScenarioLightBroken(hall + Vector3{3000, 250, 0}),
            "broken lights cover only the event radius");
      const bool wasPaused = a.paused;
      a.paused = false;
      for (int n = 0; n < 90; ++n)
        a.Present(1.f / 60);
      a.paused = wasPaused;
      int inRadius = 0, dark = 0;
      for (auto *lamp : a.lamps) {
        const auto at = lamp->GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
        if (a.ScenarioLightBroken(at)) {
          ++inRadius;
          dark += lamp->IsDark();
        }
      }
      std::printf("event lights: %d in radius, %d dark\n", inRadius, dark);
      Check(inRadius == 0 || dark == inRadius, "lights inside the event radius stay dark");
      s.flags["lights.darken"] = true;
      Check(a.ScenarioLightBroken(hall + Vector3{3000, 250, 0}),
            "darken turns every light out");
      s.flags.erase("lights.darken");
      // v5 5.5 TRG01_14: chased into the shop, Stitch roars and the whole
      // map goes dark; then the chase goes on.
      const auto *shop = s.Find("TRG01_14");
      Check(shop != nullptr, "TRG01_14 shop trigger placed");
      if (shop) {
        const bool scripted = s.scriptMonster;
        s.scriptMonster = false;
        s.knockID.clear();
        a.brain->Reset(shop->transform.position + Vector3{-700, 0, 0});
        a.brain->ChangeState(StitchState::Chase);
        a.player->Teleport(shop->transform.position);
        tick(.1f);
        Check(s.fired.contains("TRG01_14") && a.brain->GetAction() == StitchAction::Roaring,
              "being chased into the shop fires TRG01_14 and Stitch roars");
        tick(a.config.roarTime + .2f);
        Check(s.Flag("lights.darken") && !s.scriptMonster &&
                  a.brain->GetState() == StitchState::Chase,
              "after the roar the map is dark and the chase resumes");
        s.flags.erase("lights.darken");
        s.flags["chase"] = false;
        a.brain->ChangeState(StitchState::Patrol);
        s.scriptMonster = scripted;
      }
      {
        // v5 4.14: after a death the doll waits seated until any key, then
        // Wake_Up plays with movement locked.
        const auto at = a.player->GetPosition();
        const float clock = s.time;
        a.respawnWaiting = true;
        PrototypeCommand idle;
        for (int n = 0; n < 30; ++n)
          a.Simulate(idle, 1.f / 60);
        Check(a.respawnWaiting && s.time == clock &&
                  PrototypeMath::Distance(a.player->GetPosition(), at) < .01f,
              "after a death the world waits at the checkpoint for a key");
        PrototypeCommand key;
        key.feet.push_back(0);
        a.Simulate(key, 1.f / 60);
        Check(!a.respawnWaiting, "any key wakes the doll up");
        const bool locked = a.wakeLockRemaining > 0;
        PrototypeCommand walk;
        walk.forward = 1;
        walk.feet = {1};
        const auto before = a.player->GetPosition();
        a.Simulate(walk, 1.f / 60);
        Check(!locked || PrototypeMath::Distance(a.player->GetPosition(), before) < .01f,
              "movement waits while Wake_Up plays");
        a.wakeLockRemaining = 0;
      }
    }
    // Complete the actual 1F event chain before crossing into B1F.
    s.flags["chase"] = false;
    s.knockID.clear();
    a.player->Teleport(s.Find("TRG01_08")->transform.position);
    a.brain->Reset(s.Find("barricade.approach")->transform.position);
    tick(26);
    Check(s.Flag("glass.breached") && s.Flag("broken:barricade") &&
              s.Flag("broken:break.table"),
          "first glass breaks the authored barricade and designated table");
    Check(s.fired.contains("TRG01_08"), "breach event is one-shot");
    // Decided 2026-12-08: the staff room keycard door opens only through its
    // inner card reader with the temporary staff card; from inside the door
    // itself takes no interaction.
    auto *staff = a.ScenarioBinding("staff.door");
    auto *reader = a.ScenarioBinding("staff.lever");
    const auto staffCard = std::find_if(
        a.contentScene->gameplay.begin(), a.contentScene->gameplay.end(),
        [](auto &b) { return b.item.role == "card1"; });
    Check(staff && reader && staffCard != a.contentScene->gameplay.end(),
          "staff door, its inner card reader and the temporary card are authored");
    s.flags["card1"] = false;
    a.UseScenarioInteraction(*reader);
    Check(!s.Flag("staff.opened"),
          "staff card reader rejects use from outside the room");
    a.player->Teleport(s.Find("staff.room")->transform.position);
    a.UseScenarioInteraction(*reader);
    a.StepContentGameplay(.01f);
    {
      bool locked = false;
      const int readerIndex = int(reader - a.contentScene->gameplay.data());
      const auto label = a.InteractionActionLabel({BabyDollApplication::InteractionKind::Authored, readerIndex}, locked);
      Check(!s.Flag("staff.opened") && !staff->door->state.targetOpen && locked,
            "without the staff card the inner reader stays shut and greyed");
      (void)label;
    }
    a.UseScenarioInteraction(*staff);
    a.StepContentGameplay(.01f);
    Check(!staff->door->state.targetOpen && !s.Flag("staff.opened"),
          "the staff door itself cannot be used from inside");
    {
      // From inside no door prompt at all, wherever the player stands in the room.
      bool doorOffered = false;
      const auto *room = s.Find("staff.room");
      const auto doorAt = staff->item.transform.position;
      for (float f : {.3f, .5f, .7f, .85f}) {
        Vector3 p = room->transform.position + (doorAt - room->transform.position) * f;
        p.y = room->transform.position.y;
        if (!a.ScenarioContains(*room, p))
          continue;
        a.player->Teleport(p);
        const auto pick = a.SelectV4Interaction();
        doorOffered = doorOffered || (pick.kind == BabyDollApplication::InteractionKind::Authored &&
                                      &a.contentScene->gameplay[pick.index] == staff);
      }
      Check(!doorOffered, "from inside the staff room the door offers no prompt");
    }
    a.player->Teleport(s.Find("staff.room")->transform.position);
    a.UseScenarioInteraction(*staffCard);
    Check(s.Flag("card1"), "temporary staff card picked up in the staff room");
    {
      bool locked = true;
      const int readerIndex = int(reader - a.contentScene->gameplay.data());
      Check(a.InteractionActionLabel({BabyDollApplication::InteractionKind::Authored, readerIndex}, locked) == "카드키 사용" && !locked,
            "with the card the reader prompt reads 카드키 사용");
    }
    a.UseScenarioInteraction(*reader);
    a.StepContentGameplay(.01f);
    Check(s.Flag("staff.opened") && staff->door->state.targetOpen &&
              !staff->door->state.locked && staff->door->state.unlockedOnce &&
              s.Flag("card1"),
          "the card at the inner reader opens the door (first unlock) and keeps the card for the stairs");
    a.brain->Reset(s.Find("staff.room")->transform.position);
    staff->door->SetState(false, true, 1);
    a.player->Teleport(s.Find("staff.room")->transform.position);
    a.UseScenarioInteraction(*staff);
    tick(.1f);
    Check(!s.Flag("staff.trapped") && staff->door->state.targetOpen,
          "from inside the door cannot be closed, so no trap");
    staff->door->SetState(false, true, 1);
    a.player->Teleport({s.Find("staff.door")->transform.position.x - 90, 0,
                        s.Find("staff.door")->transform.position.z});
    a.UseScenarioInteraction(*staff);
    tick(.1f);
    Check(s.Flag("staff.trapped"), "staff room close detects creature inside");
    // v5 5.1.3 (2008) confinement: roar -> knocks by door kind -> break -> roar.
    Check(s.knockID == "staff.door" && s.knockTrapped && s.knockRoar > 0 &&
              a.brain->GetAction() == StitchAction::Roaring,
          "trapped Stitch roars before knocking");
    a.player->Teleport(
        {590 * s.Tune("spaceScale1", 1), 0, -170 * s.Tune("spaceScale1", 1)});
    {
      float waited = 0;
      while (staff->door->state.knocks == 0 && waited < 10) {
        tick(.1f);
        waited += .1f;
      }
      std::printf("  staff trap: first knock after %.1f s\n", waited);
      Check(waited >= a.config.roarTime && staff->door->state.knocks > 0 &&
                !staff->door->state.targetOpen,
            "trapped creature approaches staff door and actually starts knocking after the roar");
      const int breakKnocks = a.ScenarioDoorBreakKnocks(*staff->door);
      Check(breakKnocks == int(s.Tune("reinforcedDoorBreakCount", 10)),
            "the staff keycard door takes ReinforcedDoorBreakCount knocks");
      while (staff->door->state.knocks < breakKnocks - 1 && waited < 30) {
        tick(.1f);
        waited += .1f;
      }
      Check(!staff->door->state.targetOpen && !staff->door->state.broken,
            "staff door holds until the last knock");
      while (!staff->door->state.broken && waited < 30) {
        tick(.1f);
        waited += .1f;
      }
      Check(staff->door->state.broken && staff->destroyed && s.Flag("broken:staff.door") &&
                staff->door->state.knocks == breakKnocks,
            "the staff door breaks on the last knock");
      Check(s.knockBroken && a.brain->GetAction() == StitchAction::Roaring,
            "breaking out of confinement, Stitch roars again");
      tick(a.config.roarTime + .2f);
      Check(s.knockID.empty() && !s.knockTrapped,
            "after the second roar the confinement sequence ends");
    }

    auto *firstFloorBrain=a.brain;
    const auto actorsBeforeDescent=a.world->GetGameObjects().size();
    a.UseScenarioInteraction(*a.ScenarioBinding("stairs.door"));
    Check(s.Flag("stairs.unlocked") && !s.Flag("card1"),
          "stair reader consumes temporary card once");
    a.player->Teleport(s.Find("TRG01_12")->transform.position);
    tick(2.5f);
    Check(s.chapter == 2 && s.stage == 1,
          "1F stairs transition to B1F upper corridor");
    Check(a.brain!=firstFloorBrain && a.monsterObject==GameRig::Find(*a.world,"stitchBasement") &&
          firstFloorBrain->GetPosition().y>-100 &&
          GameRig::Find(*a.world,"stitch")->GetComponent<TransformComponent>()->GetScale().x<.001f,
          "descent activates the preplaced basement Stitch and leaves 1F Stitch behind");
    Check(a.world->GetGameObjects().size()==actorsBeforeDescent,
          "floor transition never spawns gameplay actors");
    auto *barrier=a.ScenarioBinding("stairs.shutter");
    if(barrier)std::printf("  stair shutter closed=%d door=%d passable=%d obstacle=%zu/%zu enabled=%d role=%s\n",s.shutters["stairs.shutter"].closed,int(barrier->door!=nullptr),barrier->door?int(barrier->door->IsPassable()):-1,barrier->obstacle,a.space.obstacles.size(),barrier->obstacle<a.space.obstacles.size()?int(a.space.obstacles[barrier->obstacle].enabled):-1,barrier->item.role.c_str());
    Check(barrier && s.shutters["stairs.shutter"].closed && barrier->door &&
          !barrier->door->IsPassable() && a.space.obstacles[barrier->obstacle].enabled,
          "stair fire shutter closes and blocks the return path");
    a.FilterScenarioPatrol();
    const auto basementRoute=a.brain->GetPatrolRoute(-1280);
    std::printf("  basement start %.0f %.0f %.0f, reachable patrol points %zu\n",a.brain->GetPosition().x,a.brain->GetPosition().y,a.brain->GetPosition().z,basementRoute.size());
    Check(basementRoute.size()>=2,"basement Stitch starts on a connected patrol route outside the locked room");
    {
      StitchBrainComponent patrol;
      patrol.Reset(a.brain->GetPosition()); patrol.SetPatrolRoute(basementRoute,0.f);
      StitchObservation silent; silent.playerPosition={0,0,0}; silent.playerFloor=a.config.FloorAt(0);silent.catchBlocked=true;
      const auto start=patrol.GetPosition();
      for(int n=0;n<1800;++n)patrol.Step(silent,1.f/120,a.config,a.space);
      Check(std::abs(patrol.GetPosition().y-start.y)<1 && (patrol.GetPosition()-start).Length()>a.config.monsterRadius*2,
            "basement Stitch actually walks his own floor instead of standing trapped or following upstairs");
    }
    Check(!visibleMesh("toilet.m") && visibleMesh("L2:connector"),
          "chapter change detaches 1F meshes and restores B1F art");
    a.UseScenarioInteraction(*a.ScenarioBinding("belt.top"));
    tick(8);
    Check(s.ride == 0 && a.player->GetPosition().y < -1200,
          "descending belt reaches the lower doll warehouse");
    a.UseScenarioInteraction(*a.ScenarioBinding("belt.panel"));
    Check(s.readID.empty() && !s.Flag("belt.up"),
          "belt puzzle rejects missing power/card/elevator prerequisites");
    a.inventory->Restore({0, 102});
    a.UseScenarioInteraction(*a.ScenarioBinding("connector.slot"));
    tick(.1f);
    Check(s.Flag("power") && !s.Flag("elevator.power"),
          "connector restores facilities but not elevator power");
    auto *card = &*std::find_if(a.contentScene->gameplay.begin(),
                                a.contentScene->gameplay.end(),
                                [](auto &b) { return b.item.role == "card2"; });
    a.UseScenarioInteraction(*card);
    Check(s.Flag("card2") && !a.inventory->Get(1),
          "master card permission leaves inventory free");
    a.UseScenarioInteraction(*a.ScenarioBinding("shutter.panel"));
    Check(s.readID == "shutter.panel", "security plan opens");
    a.brain->Reset(s.Find("doll.room")->transform.position);
    s.intents = {"shutter|doll.shutter", "close"};
    tick(.1f);
    Check(s.Flag("confined") && s.shutters["doll.shutter"].closed,
          "remote shutter actually confines the creature");
    a.RefreshScenarioVisuals();
    Check(!a.UseScenarioDoor(*a.ScenarioBinding("doll.shutter"),1.f/120),
          "nearby closed fire shutter never freezes unrelated AI movement");
    Check(!a.scenarioVisualCache.at("doll.shutter").visible && a.scenarioVisualCache.at("presentation.b1.shutter.doll.shutter").visible,
          "closed fire shutter replaces the hinged personnel door visually");
    a.UseScenarioInteraction(*a.ScenarioBinding("generator"));
    Check(s.mini.mode == "generator",
          "generator starts only after preparation");
    tick(.5f);
    Check(s.shutters["doll.shutter"].closed&&!s.shutters["doll.shutter"].broken,
          "generator noise does not open the confinement instantly");
    {
      auto saved=s;auto monster=a.brain->Capture();auto* shutter=a.ScenarioBinding("doll.shutter");
      auto doorState=shutter->door->state;bool wasDestroyed=shutter->destroyed;bool collision=a.space.obstacles[shutter->obstacle].enabled;
      const auto restore=[&]{s=saved;a.brain->Restore(monster);shutter->destroyed=wasDestroyed;shutter->door->Restore(doorState);a.space.obstacles[shutter->obstacle].enabled=collision;a.RefreshScenarioVisuals();};
      tick(15);
      Check(s.shutters["doll.shutter"].broken&&!s.shutters["doll.shutter"].closed&&shutter->destroyed,
            "design: generator noise breaks the actual shutter after its 3.2s bash budget");
      restore();
      // Design: once called, Stitch keeps bashing after the noise stops until
      // he gives up. Stop the generator almost at once and watch.
      // StepScenario alone does not tick the brain, so hold the state the
      // forced alarm puts him in (Suspicious) by hand.
      s.mini.mode.clear();s.readID.clear();s.alarmTime=.2f;
      a.brain->ChangeState(StitchState::Suspicious);
      tick(.3f);
      Check(s.alarmTime<=0&&s.Flag("alarm.pursuit"),"alarm ended but Stitch still pursues its source");
      tick(12);
      Check(s.shutters["doll.shutter"].broken,"Stitch keeps bashing the shutter after the alarm stops");
      restore();
      s.mini.mode.clear();s.readID.clear();s.alarmTime=.2f;
      a.brain->ChangeState(StitchState::Suspicious);
      tick(.3f);
      a.brain->ChangeState(StitchState::Patrol);
      const float bashAtGiveUp=s.shutters["doll.shutter"].bash;
      tick(6);
      Check(!s.Flag("alarm.pursuit")&&!s.shutters["doll.shutter"].broken&&s.shutters["doll.shutter"].bash==bashAtGiveUp,
            "giving up (back to patrol) stops the bashing");
      restore();
    }
    // Design: generator progress survives leaving the puzzle (Esc).
    for (int n = 0; n < 2; ++n) {
      s.mini.marker = s.mini.target;
      s.intents.push_back("press");
      tick(.02f);
    }
    s.intents.push_back("close");
    tick(.02f);
    Check(s.mini.mode.empty()&&s.deviceProgress["generator"]==2,"closing the generator keeps two successes");
    a.UseScenarioInteraction(*a.ScenarioBinding("generator"));
    Check(s.mini.mode=="generator"&&s.mini.successes==2,"reopening the generator resumes from saved progress");
    for (int n = 0; n < 3; ++n) {
      s.mini.marker = s.mini.target;
      s.intents.push_back("press");
      tick(.02f);
    }
    tick(8);
    Check(s.Flag("elevator.power"),
          "generator supplies cargo power after five successes");
    a.UseScenarioInteraction(*a.ScenarioBinding("belt.panel"));
    s.intents.push_back("color|B");
    tick(.02f);
    Check(s.mini.running && s.mini.index == 0,
          "belt game starts with hidden answers");
    for (int n = 0; n < 5; ++n) {
      s.intents.push_back(s.mini.colors[s.mini.permutation[s.mini.index]]
                              ? "color|P"
                              : "color|B");
      tick(.02f);
    }
    tick(.1f);
    Check(s.Flag("belt.up"), "solved wiring reverses conveyor");
    a.UseScenarioInteraction(*a.ScenarioBinding("belt.bottom"));
    tick(9);
    Check(s.alarmCount == 5 && s.fired.contains("TRG02_08"),
          "ascending belt emits five warnings and boards creature");
    tick(5);
    Check(s.ride == 0 && s.monsterBelt < 0, "both riders reach upper corridor");
    {
      // A death up the ascending belt rolls back to before the climb. Stitch
      // must restart on the respawn floor, not stay at the top until the
      // replayed belt script snaps him back down in view.
      a.BeginCaught();
      PrototypeCommand idle;
      for (int i = 0; i < int((a.config.caughtDuration + .2f) * 120); ++i)
        a.Simulate(idle, 1.f / 120);
      Check(a.player->GetMode() == PlayerMode::Moving &&
                std::abs(a.brain->GetPosition().y - a.player->GetPosition().y) < 300,
            "death up the belt restarts Stitch on the respawn floor");
      a.UseScenarioInteraction(*a.ScenarioBinding("belt.bottom"));
      tick(9);
      tick(5);
      Check(s.ride == 0 && s.monsterBelt < 0, "retried belt climb reaches the upper corridor");
    }
    {
      // Design: the card must be held at the reader (1s, within 230cm).
      const auto beforeReader = a.player->GetPosition();
      const auto reader = s.Find("cargo.reader")->transform.position;
      const Vector3 standing{reader.x, a.player->GetPosition().y, reader.z};
      a.player->Teleport(standing);
      a.UseScenarioInteraction(*a.ScenarioBinding("cargo.reader"));
      Check(s.cargoRead > 0 && !s.Flag("cargo.started"), "cargo reader starts a timed card read");
      a.player->Teleport(s.Find("generator")->transform.position);
      tick(.1f);
      Check(s.cargoRead <= 0 && !s.Flag("cargo.started"), "walking away cancels the card read");
      a.player->Teleport(standing);
      a.UseScenarioInteraction(*a.ScenarioBinding("cargo.reader"));
      tick(.5f);
      Check(!s.Flag("cargo.started"), "card read needs the full hold time");
      tick(.6f);
      Check(s.Flag("cargo.started"), "holding the card for one second starts the cargo ending");
      a.player->Teleport(beforeReader);
    }
    tick(22);
    Check(a.progress.stage == EscapeStage::Cleared &&
              s.fired.contains("TRG02_10"),
          "cargo escape, descent and crowd reveal finish the chapter");
    {
      auto doll = std::find_if(a.contentScene->gameplay.begin(),
                               a.contentScene->gameplay.end(),
                               [](auto &b) { return b.item.role == "doll"; });
      auto radio = std::find_if(a.contentScene->gameplay.begin(),
                                a.contentScene->gameplay.end(),
                                [](auto &b) { return b.item.role == "radio"; });
      Check(doll != a.contentScene->gameplay.end() &&
                radio != a.contentScene->gameplay.end() &&
                doll->item.keyID != radio->item.keyID,
            "different lure items retain independent inventory identity");
      a.inventory->Restore({0, doll->item.keyID});
      doll->acquired = true;
      Check(a.DropScenarioItem(),
            "wind-up doll can be placed from the existing inventory");
      const auto placed = doll->lurePosition;
      a.StepContentGameplay(.2f);
      Check((doll->lurePosition - placed).Length() > 1,
            "wind-up doll actually moves on authored ground");
      a.inventory->Restore({0, radio->item.keyID});
      radio->acquired = true;
      Check(a.DropScenarioItem(),
            "radio placement selects the correct held item");
      const auto stationary = radio->lurePosition;
      a.StepContentGameplay(.2f);
      Check((radio->lurePosition - stationary).Length() < .01f,
            "radio lure stays stationary");
      tick(2.9f); // design: 3.2s quiet crackle phase, five crackles
      auto lr = std::find_if(s.lures.begin(), s.lures.end(), [&](auto &l) {
        return l.id == radio->item.designID;
      });
      Check(lr != s.lures.end() && lr->crackles == 5,
            "radio emits exactly five startup crackles before its lure");
      {const auto *chick=s.Find("L1:lv6spsc3lkr2a"),*soundDoll=s.Find("L2:spodsacrn2qv6");
      Check(std::abs(radio->item.mechanismSeconds-13.2f)<.01f&&chick&&std::abs(chick->mechanismSeconds-10.f)<.01f&&soundDoll&&std::abs(soundDoll->mechanismSeconds-10.f)<.01f&&std::abs(soundDoll->mechanismRadius-4500.f)<.01f,
            "v5 4.7.2: lure timings radio 3.2+10s, 1F chick 10s, sound doll 10s / 4500cm");}
      a.StepContentGameplay((std::max)(doll->item.mechanismSeconds,
                                       radio->item.mechanismSeconds) +
                            1);
      tick(1);
      Check(!doll->destroyed && !radio->destroyed && !doll->acquired && !radio->acquired,
            "v5 4.7.2: a finished, unbroken lure is left to be picked up again");
      {
        // Design: once Stitch heads for a lure he investigates it to the end.
        const auto monster = a.brain->Capture();
        auto heading = monster;
        heading.state = StitchState::Suspicious;
        heading.destination = doll->lurePosition;
        a.brain->Restore(heading);
        // At 4500 cm the radio placed above is also being investigated; isolate the doll.
        s.lures.clear();
        s.lures.push_back({doll->item.designID, doll->item.mechanismSeconds + .1f, 0, 0, false});
        tick(.1f);
        Check(s.lures.size() == 1 && s.lures.back().investigating,
              "sound over, Stitch keeps investigating the lure he was heading to");
        a.brain->Reset(doll->lurePosition);
        tick(.05f);
        Check(s.lures.empty(), "reaching the lure ends the investigation");
        a.brain->Restore(monster);
        s.lures.push_back({doll->item.designID, doll->item.mechanismSeconds + .1f, 0, 0, false});
        tick(.05f);
        Check(s.lures.empty(), "a lure Stitch was not heading to ends with its sound");
      }
    }
    Check(a.checkpoint.scenarioState.size() > 0,
          "progress checkpoints include scenario state");
    a.online = std::make_unique<BabyDollOnline>();
    a.online->fingerprint = "scenario-test";
    auto live = a.CaptureScenarioOnline();
    std::uint64_t hash = 1469598103934665603ull;
    for (auto byte : live) {
      hash ^= byte;
      hash *= 1099511628211ull;
    }
    Check(a.ApplyScenarioOnline(live, hash),
          "authoritative LAN state roundtrips with identical hash");
    auto corrupt = live;
    corrupt.resize(20);
    Check(!a.ApplyScenarioOnline(corrupt, hash),
          "truncated LAN state rejected before world mutation");
    a.online.reset();
    a.RefreshScenarioVisuals();
    a.Present(1);
    a.PresentScenarioCamera();
    editor->StopPlay(selection);
    Check(!PrototypeMap::active, "Stop restores untouched edit World");
    done = true;
    engine->RequestExit();
  }

auto LevelScenarioTests::OnShutdown() noexcept -> void {
    if (editor) {
      editor->StopPlay(selection);
      editor.reset();
    }
    // Stop returns selection to the edit World; detach while that World lives.
    selection.SetWorld(nullptr);
    target.Shutdown();
    PrototypeMap::active = nullptr;
    PrototypeMap::host = nullptr;
  }
