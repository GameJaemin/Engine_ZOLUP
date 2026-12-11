#include "GameStartApplication.h"
#include "LevelTransitionComponent.h"
#include "OrbitCameraComponent.h"
#include "BabyDollApplication.h"
#include "CheckpointWriter.h"
#include "Engine.h"
#include "GameObject.h"
#include "Paths.h"
#include "PatrolRouteAuthoring.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "PrototypeTypes.h"
#include "TraversalComponent.h"
#include "LayerNavigation.h"
#include "SoundRingAppearanceComponent.h"
#include <chrono>
#include <map>
#include "Component/StaticMeshComponent.h"
#include "Mesh/StaticMesh.h"
#include "CameraCeiling.h"
#include "ContentSceneState.h"
#include "Component/CameraComponent.h"
#include "Component/SkyLightComponent.h"
#include "Component/SpotLightComponent.h"
#include "Component/PointLightComponent.h"
#include "ProximityLightComponent.h"
#include "Component/TransformComponent.h"
#include "InteractionOverlaps.h"
#include "InteractionVolumes.h"
#include "InteractionAssist.h"
#include "HandInventoryComponent.h"
#include "Scene/LevelLoader.h"
#include "World.h"
#include "WorldContext.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace {
// The story starts on 1F; B1F is loaded from the 1F stairs (nextLevel).
constexpr const char *FirstFloorMap = "Game/Content/Maps/L_1F_Exhibition.level.json";
// The floor the player last reached, so Continue resumes on that floor.
constexpr const char *CurrentMapFile = "Binaries/BabyDollSave/current-map.txt";
std::string ReadCurrentMap() {
  std::filesystem::path file, map;
  if (!Paths::GetAbsolutePath(CurrentMapFile, file))
    return FirstFloorMap;
  std::ifstream in(file);
  std::string level;
  if (!std::getline(in, level) || level.empty() || !level.ends_with(".level.json") ||
      !Paths::GetAbsolutePath(level, map) || !std::filesystem::exists(map))
    return FirstFloorMap;
  return level;
}
void WriteCurrentMap(const std::string &level) {
  std::filesystem::path file;
  std::error_code error;
  if (!Paths::GetAbsolutePath(CurrentMapFile, file))
    return;
  std::filesystem::create_directories(file.parent_path(), error);
  std::ofstream(file, std::ios::trunc) << level << '\n';
}
} // namespace

struct GameStartApplication::Impl {
  Engine *engine = nullptr;
  WorldContext *context = nullptr;
  PrototypeMapViewport *viewport = nullptr;
  BabyDollOnlineLaunch launch;
  bool test;
  int frames = 0;
  Vector3 initialPosition;
  std::string pendingLevel; // level change asked by the session, loaded next update
  std::string pendingArrival, arrival; // designID to arrive at in that map
  bool continued = false;   // the current map was loaded by a floor change
  int floorFrames = -1;     // test: frames since the B1F map became ready
  bool sawFadeOut = false;  // test: the 1F Level Transition faded the screen out
  int stairsWalk = -1;      // test: frames spent walking down the 1F stairs
  bool Load(const std::string &level) {
    std::filesystem::path path;
    context->SetWorld(std::make_unique<World>());
    return Paths::GetAbsolutePath(level, path) && LoadLevel(path, *context->GetWorld());
  }
  explicit Impl(const BabyDollOnlineLaunch &value, bool check)
      : launch(value), test(check) {}
  // Every crawl passage takes the player from one end to the other, standing on a floor.
  void CheckPassages(BabyDollApplication &app, const char *floor) {
    auto &t = *app.traversal;
    const auto home = app.player->GetPosition();
    int crawled = 0;
    bool ok = true;
    for (int i = 0; i < int(t.links.size()); ++i) {
      if (t.links[i].kind != TraversalKind::Crawl)
        continue;
      app.player->Teleport(t.links[i].start);
      const bool passed = t.Begin(i, *app.player, app.config, &app.space) &&
                          t.PassThrough(*app.player, app.space, app.config);
      const auto p = app.player->GetPosition();
      const auto ground = app.space.GroundHeight(p, p.y);
      const bool standing = passed && ground && std::abs(*ground - p.y) < 2;
      std::printf("  %s passage %d: (%.0f, %.0f, %.0f) -> (%.0f, %.0f, %.0f) %s\n", floor, i, t.links[i].start.x,
                  t.links[i].start.y, t.links[i].start.z, p.x, p.y, p.z, standing ? "ok" : "FAILED");
      ok = ok && standing;
      t.Reset();
      ++crawled;
    }
    app.player->Teleport(home);
    Check(ok && crawled > 0, floor[0] == '1' ? "every 1F crawl passage lands on a floor"
                                             : "every B1F crawl passage lands on a floor");
  }
  void Check(bool ok, const char *message) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", message);
    std::fflush(stdout);
    if (!ok)
      throw std::runtime_error(message);
  }
};
GameStartApplication::GameStartApplication(const BabyDollOnlineLaunch &launch,
                                           bool test)
    : impl(std::make_unique<Impl>(launch, test)) {}
GameStartApplication::~GameStartApplication() = default;
bool GameStartApplication::OnInitialize(Engine &engine) {
  auto &s = *impl;
  s.engine = &engine;
  PrototypeMap::host = &engine;
  if (s.launch.host || s.launch.join)
    PrototypeMap::onlineLaunch = s.launch;
  s.context = &engine.CreateWorldContext();
  if (!s.Load(s.test ? FirstFloorMap : ReadCurrentMap()))
    return false;
  auto viewport = std::make_unique<PrototypeMapViewport>();
  s.viewport = viewport.get();
  viewport->SetDirectWindowOutput(true);
  engine.AddViewport(std::move(viewport));
  return true;
}
void GameStartApplication::OnUpdate(const InputState &input, float) {
  auto &s = *impl;
  if (!s.pendingLevel.empty()) {
    // Floor change: the old World (and its map runner) ends here, outside any
    // World update; the Engine begins the new one after this update.
    const auto level = std::exchange(s.pendingLevel, {});
    s.arrival = std::exchange(s.pendingArrival, {});
    s.viewport->ClearCaptures();
    if (!s.Load(level))
      throw std::runtime_error("다음 층 맵을 불러오지 못했습니다: " + level);
    s.continued = true;
    if (!s.test)
      WriteCurrentMap(level);
    return;
  }
  auto *map = PrototypeMap::active;
  if (!map)
    return; // Engine begins the loaded World after this first update.
  map->standaloneGame = true;
  const bool starting = !map->IsReady();
  if (starting) {
    map->continueRun = std::exchange(s.continued, false);
    map->arrivalID = std::exchange(s.arrival, {});
  }
  map->Prepare();
  if (!map->IsReady())
    throw std::runtime_error("게임 맵을 시작하지 못했습니다.");
  if (s.test && starting && map->continueRun) {
    map->GetSession()->checkpointWriter.reset(); // keep the user's saves
    s.floorFrames = 0;
  }
  if (s.test && s.floorFrames >= 0) {
    map->RouteInput({}, false);
    return;
  }
  if (s.test) {
    InputState testInput;
    auto &app = *map->GetSession();
    if (s.frames == 0) {
      map->RouteInput({}, true); // Also exercise native keyboard setup/cleanup.
      s.initialPosition = app.player->GetPosition();
    }
    if (s.frames == 8) {
      app.playerUi->selected = app.HasSavedRun() ? 2 : 1;
      testInput.PressKey(Key::Enter);
    }
    if (s.frames == 12) {
      s.Check(app.playerUi->screen == 1,
              "title selection opens settings before gameplay");
      testInput.PressKey(Key::Escape);
    }
    if (s.frames > 15)
      testInput.PressKey(Key::S);
    map->RouteInput(testInput, false);
  } else
    map->RouteInput(input);
}
void GameStartApplication::OnGui() {
  auto &s = *impl;
  if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
    const bool windowed = s.engine->GetWindowMode() == WindowMode::Windowed;
    s.engine->SetWindowMode(windowed ? WindowMode::WindowedFullscreen
                                     : WindowMode::Windowed);
  }
  auto *map = PrototypeMap::active;
  if (!map || !map->IsReady())
    return;
  map->Advance();
  if (auto request = map->TakeRequestedLevel(); !request.level.empty()) {
    s.pendingLevel = std::move(request.level);
    s.pendingArrival = std::move(request.arrival);
    return;
  }
  auto &app = *map->GetSession();
  const auto *vp = ImGui::GetMainViewport();
  // Render the scene and retained widgets at the final backbuffer resolution.
  // Sampling the composed game texture again softened text and small icons.
  app.nativeUiRect = {vp->Pos.x, vp->Pos.y, vp->Size.x, vp->Size.y};
  app.OnGui();
  s.viewport->PreparePresentation();
  if (s.test && s.stairsWalk >= 0 && s.floorFrames < 0 && app.levelTransition.level.empty()) {
    // Walk east down the stairs, one frame at a time, so the engine physics
    // reports the probe entering the Level Transition box.
    ++s.stairsWalk;
    for (int step = 0; step < 2; ++step) {
      PrototypeCommand command;
      command.forward = 1;
      if (s.stairsWalk % 12 == 0 && step == 0)
        command.feet.push_back(app.player->GetLastFoot() == 0 ? 1 : 0);
      app.Simulate(command, 1.f / 120);
    }
  }
  // The fade runs on simulation time. The app's own loop pauses while the test
  // window is not in front, so the test keeps stepping until the map changes.
  if (s.test && s.stairsWalk >= 0 && s.floorFrames < 0 && !app.levelTransition.level.empty())
    app.Simulate({}, 1.f / 60);
  if (s.test && s.stairsWalk > 0 && s.stairsWalk % 30 == 0 && app.levelTransition.level.empty()) {
    const auto p = app.player->GetPosition();
    std::printf("  stairs walk (%.0f, %.0f, %.0f)\n", p.x, p.y, p.z);
  }
  if (s.test && s.floorFrames < 0 && s.frames > 30 && app.LevelFadeAlpha() > .5f)
    s.sawFadeOut = true;
  if (s.test && s.floorFrames >= 0) {
    if (s.floorFrames == 0)
      s.Check(s.sawFadeOut && app.LevelFadeAlpha() > .5f,
              "the Level Transition fades out on 1F and back in on B1F");
    if (++s.floorFrames == 10) {
      const auto *start = app.levelScenario->Find("b1.start");
      s.Check(app.mapStartChapter == 2 && app.levelScenario->chapter == 2,
              "the 1F stairs Level Transition loads the B1F map at chapter 2");
      // A window that is not in front pauses any game (focus loss); only then is
      // a pause expected here. The title must never come back.
      DWORD process = 0;
      GetWindowThreadProcessId(GetForegroundWindow(), &process);
      const bool focused = process == GetCurrentProcessId();
      std::printf("  B1F start: focused=%d paused=%d captured=%d title=%d\n", int(focused), int(app.paused), int(app.captured), int(app.StartScreenOpen()));
      // StartScreenOpen() is "paused before any scenario time": a focus-loss
      // pause at the first B1F frame looks the same, so only a focused window
      // can tell the title apart.
      s.Check(!focused || (!app.StartScreenOpen() && !app.paused && app.captured),
              "B1F starts playing at once, without the title");
      s.Check(start && (app.player->GetPosition() - start->transform.position).Length() < 50,
              "the player arrives at b1.start");
      s.Check(start && std::abs(std::remainder(app.player->GetYaw() - start->transform.rotation.ToEulerAngles().yaw, 360.f)) < 1,
              "the player faces the way b1.start faces");
      s.CheckPassages(app, "B1F");
      const auto before = app.player->GetPosition();
      std::printf("  B1F arrival (%.1f, %.1f, %.1f) (after passages)\n", before.x, before.y, before.z);
      for (int frame = 0; frame < 480; ++frame) {
        PrototypeCommand command;
        command.forward = 1;
        if (frame % 24 == 0)
          command.feet.push_back(app.player->GetLastFoot() == 0 ? 1 : 0);
        app.Simulate(command, 1.f / 120);
      }
      const auto after = app.player->GetPosition();
      std::printf("  B1F walk end (%.1f, %.1f, %.1f)\n", after.x, after.y, after.z);
      s.Check((after - before).Length() > 50, "the player walks on B1F");
      s.engine->RequestExit();
    }
    return;
  }
  if (s.test && ++s.frames == 30) {
    s.Check(s.viewport->GetRenderTarget()==nullptr,
            "game UI renders directly at window pixels without an intermediate scaled texture");
    s.Check(app.StartScreenOpen() && app.paused && !app.captured,
            "default game launch stays at the title until Start or Continue");
    s.Check(app.levelScenario->time == 0 &&
                (app.player->GetPosition() - s.initialPosition).Length() <
                    .001f,
            "title navigation does not advance story or move the player");
    s.Check(app.playerUi && app.playerUi->screen == 0,
            "Escape returns from settings to the title");
    // Exercise Start without changing the user's existing checkpoint file.
    auto checkpointWriter = std::move(app.checkpointWriter);
    app.BeginWidgetRun(false);
    app.checkpointWriter = std::move(checkpointWriter);
    s.Check(!app.paused && app.captured && app.playerUi->transition > 0 &&
                app.wakeLockRemaining >= app.playerUi->transitionDuration,
            "Start leaves the title through the camera transition with "
            "gameplay input locked");
    {
      auto *cameraTransform =
          app.camera->GetGameObject()->GetComponent<TransformComponent>();
      auto angle = [](const Quaternion &a, const Quaternion &b) {
        const float dot = std::abs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
        return 2.f * std::acos(std::clamp(dot, 0.f, 1.f)) * 57.2957795f;
      };
      const auto titleRotation = app.playerUi->transitionFrom.rotation;
      app.Present(0);
      app.UpdateWidgetMenus({}, 0);
      s.Check(angle(titleRotation, cameraTransform->GetRotationQuaternion()) < .1f,
              "Start preserves the title camera facing at the first transition frame");
      auto previous = cameraTransform->GetRotationQuaternion();
      float maxTurn = 0;
      const int steps = int(std::ceil(app.playerUi->transitionDuration * 120)) + 1;
      for (int frame = 0; frame < steps; ++frame) {
        app.Present(1.f / 120);
        app.UpdateWidgetMenus({}, 1.f / 120);
        const auto current = cameraTransform->GetRotationQuaternion();
        maxTurn = (std::max)(maxTurn, angle(previous, current));
        previous = current;
      }
      app.Present(0);
      const float handoff = angle(previous, cameraTransform->GetRotationQuaternion());
      std::printf("  title camera: maximum turn %.3f deg/frame, handoff %.3f deg\n",
                  maxTurn, handoff);
      s.Check(app.playerUi->transition == 0 && maxTurn < 5.f && handoff < .1f,
              "the title camera turns smoothly and hands off to the gameplay facing without a snap");
    }
    // Floor change: stand in the 1F stairs exit (TRG01_12) once the stairs are open.
    s.Check(app.mapNextLevel == "Game/Content/Maps/L_B1F_Factory.level.json",
            "the game starts on the 1F floor map, which leads to B1F");
    s.CheckPassages(app, "1F");
    {
      // Stitch no-entry on the real 1F (Docs/Stitch_출입제한_설계.md): the map
      // passes the load check, every stall door is shut to him, both restroom
      // entrances have a spot outside, and a goal inside a restroom is walked
      // to that spot instead.
      s.Check(app.ValidateStitchAccess(), "1F passes the Stitch no-entry load check");
      int stalls = 0, stallsBlocked = 0, entrances = 0;
      bool approachOutside = true;
      for (const auto &b : app.contentScene->gameplay) {
        if (!b.door)
          continue;
        // Stall doors load under generated ids (content.<guid>), so find them
        // by place: a door standing inside a restroom.
        Vector3 at = b.item.transform.position;
        at.y = app.config.floorHeights[app.config.FloorAt(at.y)];
        if (b.item.designID != "toilet.f" && b.item.designID != "toilet.m" && app.InStitchNoEntry(at)) {
          ++stalls;
          stallsBlocked += app.StitchDoorBlocked(b) ? 1 : 0;
        } else if (b.item.designID == "toilet.f" || b.item.designID == "toilet.m") {
          const auto spot = app.StitchEntranceSpot(b);
          if (!spot)
            continue;
          ++entrances;
          // The middle of the restroom behind this door.
          Vector3 inside = b.item.transform.position;
          inside.x -= 372;
          inside.y = spot->y;
          const auto *room = app.StitchNoEntryRoom(inside);
          const Vector3 goal = app.StitchApproach(inside);
          Vector3 gap = goal - *spot;
          gap.y = 0;
          std::printf("  %s: room %s spot (%.0f, %.0f) approach (%.0f, %.0f)\n", b.item.designID.c_str(),
                      room ? room->designID.c_str() : "-", spot->x, spot->z, goal.x, goal.z);
          approachOutside = approachOutside && room && !app.InStitchNoEntry(goal) && gap.Length() < 1;
        }
      }
      std::printf("  1F stall doors %d (blocked %d), restroom entrances %d\n", stalls, stallsBlocked, entrances);
      s.Check(stalls == 6 && stallsBlocked == stalls, "every 1F restroom stall door is shut to Stitch");
      s.Check(entrances == 2 && approachOutside,
              "both 1F restroom entrances have a spot outside, and a goal inside is walked to it");
    }
    {
      // Skipping the pamphlet cutscene (TRG01_04) still brings Stitch out of
      // the glass elevator to the radio: the skip walks the scripted move at
      // once and opens the locked elevator door, as the watched move does.
      // There he breaks the radio and, on his own AI, stays smashing it
      // (smashloop) until a later patrol| sends him round the hall.
      auto &sc = *app.levelScenario;
      const auto saved = sc.flags;
      sc.runs.push_back({"skip.test", {"spawn|monster.1", "shot|monster.1|3|a", "move|radio.target|8|b",
                                       "break|radio.target", "smashloop|radio.target", "flag|radio.attack|1"}});
      for (int frame = 0; frame < 120 * 2; ++frame) {
        PrototypeCommand c;
        c.skip = frame == 60;
        app.Simulate(c, 1.f / 120);
        if (frame == 61) {
          const auto *radio = sc.Find("radio.target");
          Vector3 gap = radio ? radio->transform.position - app.brain->GetPosition() : Vector3{};
          gap.y = 0;
          std::printf("  skipped radio cutscene: Stitch %.0f cm from the radio, broken %d\n", gap.Length(), int(sc.Flag("broken:radio.target")));
          s.Check(radio && gap.Length() < 150 && sc.Flag("broken:radio.target") && sc.cut == 0 && !sc.scriptMonster,
                  "skipping the radio cutscene walks Stitch out of the elevator, he breaks the radio once and is on his own AI");
        }
      }
      // He keeps smashing the radio: every strike thuds the camera, and he
      // does not wander off while nothing calls him.
      {
        const auto *radio = sc.Find("radio.target");
        int swings = 0;
        float farthest = 0;
        bool smashing = false;
        for (int frame = 0; frame < 120 * 12; ++frame) {
          app.Simulate({}, 1.f / 120);
          app.Present(1.f / 120);
          const bool now = app.brain->GetAction() == StitchAction::Smashing;
          swings += int(now && !smashing);
          smashing = now;
          Vector3 gap = radio ? radio->transform.position - app.brain->GetPosition() : Vector3{};
          gap.y = 0;
          farthest = (std::max)(farthest, gap.Length());
        }
        std::printf("  radio smash loop: %d swings in 12 s, at most %.0f cm from the radio\n", swings, farthest);
        s.Check(radio && swings >= 5 && farthest < 200 && app.brain->GetState() == StitchState::Patrol,
                "after the radio cutscene Stitch stays at the radio and keeps smashing it");
      }
      // A later patrol| (TRG01_05/06) ends it: he patrols around the main
      // hall (1f.hall: south, east, north, west of the reception desk).
      sc.runs.push_back({"loop.end.test", {"patrol|1f.hall"}});
      const auto route = PatrolRouteAuthoring::Find(*app.world, "1f.hall");
      std::vector<bool> visited(route ? route->points.size() : 0);
      bool chased = false;
      for (int frame = 0; frame < 120 * 75; ++frame) {
        app.Simulate({}, 1.f / 120);
        chased = chased || app.brain->GetState() == StitchState::Chase;
        for (std::size_t k = 0; k < visited.size(); ++k) {
          Vector3 gap = route->points[k] - app.brain->GetPosition();
          gap.y = 0;
          visited[k] = visited[k] || gap.Length() < 80;
        }
      }
      const int reached = int(std::count(visited.begin(), visited.end(), true));
      std::printf("  hall patrol: %d of %zu points reached in 75 s (chased %d)\n", reached, visited.size(), int(chased));
      s.Check(route && route->points.size() >= 4 && !chased && reached == int(route->points.size()),
              "after breaking the hall radio Stitch patrols every point around the main hall");
      // Chase -> hide -> Stitch's call, on the real hall table (v5: hide check
      // 3 m / 2 s, table life 1, smash 1.4 s + roar 2 s). T is held to stay
      // hidden. First hide in a chase spends the table: Stitch stands at it,
      // listens and, with the heart calming, returns to patrol. A second chase
      // hide in the spent table: he smashes it, the doll is pushed out, he roars
      // and the chase goes on.
      if (auto *tb = app.ScenarioBinding("L1:hallhidewest"); tb && tb->table >= 0) {
        auto *prop = app.tables[tb->table];
        const auto exits = prop->AvailableExits(app.space, app.config.playerRadius, app.config.playerHeight);
        const auto tableBefore = prop->Capture();
        const auto brainBefore = app.brain->Capture();
        const auto playerBefore = app.player->GetPosition();
        const bool godBefore = app.godMode;
        app.godMode = true; // a caught doll would respawn and end the check
        struct Seen {
          bool smashed = false, listened = false, patrolled = false, pushedOut = false, chaseAfterRoar = false, roared = false;
          int framed = 0, looked = 0; // camera frames that show both Stitch and the doll / frames checked
          int thuds = 0;              // camera thuds started (each of Stitch's strikes)
          float dropped = 0;          // most the thud lowered the presented camera, cm
        };
        // Is the point on screen (16:9, vertical FOV of the camera) and not behind a wall?
        auto onScreen = [&](const Vector3 &point) {
          const auto *t = app.camera->GetGameObject()->GetComponent<TransformComponent>();
          const Vector3 eye = t->GetWorldTransform().position, forward = t->GetForwardVector(), up = t->GetUpVector();
          const Vector3 right = up.Cross(forward);
          const Vector3 d = point - eye;
          const float z = d.Dot(forward);
          if (z < 30.f)
            return false;
          const float halfV = app.camera->GetVerticalFovDegrees() * .5f * 0.01745329f;
          const float halfH = std::atan(std::tan(halfV) * 16.f / 9.f);
          if (std::abs(d.Dot(right)) > z * std::tan(halfH) || std::abs(d.Dot(up)) > z * std::tan(halfV))
            return false;
          const float length = d.Length();
          return app.space.CameraDistance(eye, d / length, length, 4.f, prop->obstacleIndex) >= length - 25.f;
        };
        auto hideAndWatch = [&](float seconds) {
          Seen seen;
          if (app.player->GetMode() == PlayerMode::Hidden)
            app.Interact(tb->table);
          app.player->Teleport(exits.front());
          auto chase = app.brain->Capture();
          chase.movement.Reset(exits.front() + Vector3{600, 0, 0}, 0);
          chase.state = StitchState::Chase;
          chase.action = StitchAction::Moving;
          chase.destination = exits.front();
          app.brain->Restore(chase);
          app.Interact(tb->table);
          app.impactShakeTime = 0;
          for (int frame = 0; frame < int(seconds * 120); ++frame) {
            PrototypeCommand held;
            held.interactHeld = true;
            const float shakeBefore = app.impactShakeTime;
            app.Simulate(held, 1.f / 120);
            seen.thuds += int(app.impactShakeTime > shakeBefore);
            const bool rollingOut = app.player->GetMode() == PlayerMode::Exiting && app.exitPushOut;
            if (app.brain->GetAction() == StitchAction::Smashing || rollingOut) {
              if (app.impactShakeTime > 0) {
                // Same frame twice, the second time without the thud: the difference is the thud.
                const float remaining = app.impactShakeTime;
                app.Present(0);
                const float shaken = app.camera->GetGameObject()->GetComponent<TransformComponent>()->GetPosition().y;
                app.impactShakeTime = 0;
                app.Present(0);
                const float still = app.camera->GetGameObject()->GetComponent<TransformComponent>()->GetPosition().y;
                app.impactShakeTime = remaining;
                seen.dropped = (std::max)(seen.dropped, still - shaken);
              }
              app.Present(1.f / 120);
              // After a short blend (0.3 s) into the smash shot, every frame should show both.
              if (seen.smashed && (app.brain->GetActionTime() > .3f || rollingOut)) {
                ++seen.looked;
                const bool stitchSeen = onScreen(app.brain->GetPosition() + Vector3{0, 120, 0});
                const bool dollSeen = onScreen(app.player->GetPosition() + Vector3{0, 35, 0});
                seen.framed += int(stitchSeen && dollSeen);
              }
            }
            const auto st = app.brain->GetState();
            const auto ac = app.brain->GetAction();
            seen.smashed = seen.smashed || ac == StitchAction::Smashing;
            seen.listened = seen.listened || (st == StitchState::Suspicious && ac == StitchAction::Listening);
            seen.patrolled = seen.patrolled || (!seen.smashed && st == StitchState::Patrol);
            seen.pushedOut = seen.pushedOut || (prop->IsBroken() && app.player->GetMode() != PlayerMode::Hidden);
            seen.roared = seen.roared || (seen.smashed && ac == StitchAction::Roaring);
            seen.chaseAfterRoar = seen.chaseAfterRoar || (seen.roared && ac == StitchAction::Moving && st == StitchState::Chase);
            if (seen.patrolled || seen.chaseAfterRoar)
              break;
          }
          return seen;
        };
        // Noticed: a wrong-foot noise (4500 cm) within 10 m starts a chase;
        // farther away he only comes to look (Suspicious).
        auto noticeAt = [&](Vector3 offset) {
          auto patrol = app.brain->Capture();
          patrol.movement.Reset(exits.front() + offset, 0);
          patrol.state = StitchState::Patrol;
          patrol.action = StitchAction::Waiting;
          patrol.actionTime = 0;
          app.brain->Restore(patrol);
          app.player->Teleport(exits.front());
          PrototypeCommand slip;
          slip.pulse = true;
          app.Simulate(slip, 1.f / 120);
          for (int frame = 0; frame < 30; ++frame)
            app.Simulate({}, 1.f / 120);
          return app.brain->GetState();
        };
        if (!exits.empty()) {
          // Both inside the main hall (east is its wall beyond ~11 m).
          const auto nearState = noticeAt({600, 0, 0}), farState = noticeAt({0, 0, 1600});
          std::printf("  noticed by a slip: 6 m -> state %d, 16 m -> state %d\n", int(nearState), int(farState));
          s.Check(nearState == StitchState::Chase && farState == StitchState::Suspicious,
                  "a slip within 10 m makes patrolling Stitch chase; farther away he comes to check");
        }
        if (!exits.empty()) {
          prop->Restore({1, false, false});
          const auto first = hideAndWatch(12);
          std::printf("  hall table, first chase hide: uses left %d, listened %d, patrol %d, smashed %d\n",
                      prop->GetRemainingUses(), int(first.listened), int(first.patrolled), int(first.smashed));
          s.Check(prop->GetRemainingUses() == 0 && first.listened && first.patrolled && !first.smashed && !prop->IsBroken(),
                  "hiding from a chase in a fresh table: Stitch stops at it, listens, then patrols (the table is spent, not broken)");
          const auto second = hideAndWatch(12);
          std::printf("  hall table, second chase hide: smashed %d, broken %d, pushed out %d, roared %d, chase after roar %d\n",
                      int(second.smashed), int(prop->IsBroken()), int(second.pushedOut), int(second.roared), int(second.chaseAfterRoar));
          std::printf("  smash and roll on screen: %d of %d frames show Stitch and the doll\n", second.framed, second.looked);
          std::printf("  smash camera thuds: first hide %d, second hide %d, camera dropped up to %.1f cm\n", first.thuds, second.thuds, second.dropped);
          s.Check(first.thuds == 0 && second.thuds == 2 && second.dropped > app.config.smashShakeStrength * .5f,
                  "each of Stitch's two strikes on the table thuds the camera down (none when he only listens)");
          s.Check(second.looked > 100 && second.framed >= second.looked * 9 / 10,
                  "while Stitch smashes the table and the doll rolls out, the camera shows both");
          s.Check(second.smashed && prop->IsBroken() && second.pushedOut && second.roared && second.chaseAfterRoar,
                  "hiding again in the spent table: Stitch smashes it, the doll is pushed out, he roars and the chase goes on");
        }
        // The settings menu "스티치 빨간 불" turns his red lights on and off (off by default).
        {
          const bool redBefore = app.stitchRedLightEnabled;
          app.stitchRedLightEnabled = false;
          app.Present(0);
          const bool offWorks = !app.monsterFrontLight->IsEnabled() && !app.monsterFrontFill->IsEnabled();
          app.stitchRedLightEnabled = true;
          app.Present(0);
          const bool onWorks = app.monsterFrontLight->IsEnabled() && app.monsterFrontFill->IsEnabled();
          // The editor's Enabled box on each placed light (read at Play) turns that light off.
          std::printf("  red lights placed on in the map: front %d fill %d\n", int(app.monsterFrontLightPlaced), int(app.monsterFrontFillPlaced));
          app.monsterFrontLightPlaced = false;
          app.Present(0);
          const bool editorOff = !app.monsterFrontLight->IsEnabled() && app.monsterFrontFill->IsEnabled();
          app.monsterFrontLightPlaced = true;
          app.stitchRedLightEnabled = redBefore;
          app.Present(0);
          s.Check(offWorks && onWorks, "the 스티치 빨간 불 setting switches Stitch's red lights off and on");
          s.Check(editorOff, "unticking Enabled on the placed red light in the editor keeps that light off in play");
        }
        // Put the table, the doll and Stitch back for the checks after this.
        if (app.player->GetMode() == PlayerMode::Hidden)
          app.Interact(tb->table);
        app.occupiedTable = -1;
        app.player->SetMode(PlayerMode::Moving);
        app.player->Teleport(playerBefore);
        prop->Restore(tableBefore);
        app.ApplyTableVisuals();
        app.brain->Restore(brainBefore);
        app.godMode = godBefore;
      }
      std::erase_if(sc.runs, [](const auto &r) { return r.source == "skip.test"; });
      sc.flags = saved;
      sc.moving = sc.scriptMonster = sc.visible = false;
      sc.cut = 0;
      if (const auto *home = sc.Find("monster.1"))
        app.brain->Reset(home->transform.position);
    }
    {
      // After the wake-up, the player walks from the 1F start.
      app.playerWakeRemaining = app.wakeLockRemaining = 0;
      const auto before = app.player->GetPosition();
      for (int frame = 0; frame < 480; ++frame) {
        PrototypeCommand command;
        command.forward = 1;
        if (frame % 24 == 0)
          command.feet.push_back(app.player->GetLastFoot() == 0 ? 1 : 0);
        app.Simulate(command, 1.f / 120);
      }
      const auto after = app.player->GetPosition();
      std::printf("  1F walk (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f)\n", before.x, before.y, before.z, after.x, after.y, after.z);
      s.Check((after - before).Length() > 50, "the player walks on 1F");
    }
    {
      // The exhibition opens north into the lounge wing (RenderMap has no wall there).
      const auto path = app.space.FindPath({-2150, 0, 4250}, {-2150, 0, 4600}, app.config.playerRadius, app.config.playerHeight);
      float length = 0;
      for (std::size_t k = 1; k < path.size(); ++k) length += (path[k] - path[k - 1]).Length();
      std::printf("  exhibition -> lounge: %zu points, %.0f cm\n", path.size(), length);
      s.Check(!path.empty() && length < 600, "the exhibition opens straight into the lounge wing");
      // Broken glass lies on the floor, and after the first break every patch
      // still makes the glass step noise (a repeat trigger covers it).
      int patches = 0, ok = 0;
      for (const auto &g : app.contentScene->document.items) {
        if (g.role != "glassArt") continue;
        ++patches;
        const auto at = g.transform.position;
        const auto ground = app.space.GroundHeight(at, at.y);
        bool covered = false;
        for (const auto &t : app.contentScene->document.items) {
          if (t.triggerCondition != "glass.breached" || t.triggerActions.find("noise|") != 0) continue;
          Matrix4x4 inverse;
          if (!t.transform.ToMatrix().GetAffineInverse(inverse)) continue;
          const auto local = inverse.TransformPoint(at + Vector3{0, 10, 0});
          covered = covered || (std::abs(local.x) <= t.halfExtents.x && std::abs(local.y) <= t.halfExtents.y && std::abs(local.z) <= t.halfExtents.z);
        }
        const bool onFloor = ground && std::abs(*ground - at.y) < 5;
        std::printf("  glass patch %s (%.0f, %.0f, %.0f) floor=%d sound=%d\n", g.designID.c_str(), at.x, at.y, at.z, int(onFloor), int(covered));
        ok += onFloor && covered;
      }
      s.Check(patches >= 3 && ok == patches, "every 1F broken glass patch lies on the floor and makes the glass step noise");
    }
    {
      // Entering, crawling and leaving a passage, the camera (blend included)
      // must keep the doll in view: no wall or cabinet art between them.
      auto &t = *app.traversal;
      std::vector<CameraCeiling> meshes;
      std::vector<const GameObject *> meshOwners; // a cutaway lid is hidden while crawling
      for (const auto &o : app.world->GetGameObjects()) {
        const auto *mc = o->GetComponent<StaticMeshComponent>();
        const auto *tc = o->GetComponent<TransformComponent>();
        if (!mc || !tc || !mc->GetStaticMesh() || !o->IsActiveInHierarchy()) continue;
        const auto m = tc->GetWorldMatrix();
        Vector3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
        for (const auto &v : mc->GetStaticMesh()->vertices) {
          const auto w = m.TransformPoint(v.position);
          lo = {(std::min)(lo.x, w.x), (std::min)(lo.y, w.y), (std::min)(lo.z, w.z)};
          hi = {(std::max)(hi.x, w.x), (std::max)(hi.y, w.y), (std::max)(hi.z, w.z)};
        }
        bool closeBy = false;
        for (const auto &L : t.links)
          if (L.kind == TraversalKind::Crawl) {
            const auto c = (L.start + L.end) * .5f;
            closeBy = closeBy || (hi.x > c.x - 700 && lo.x < c.x + 700 && hi.z > c.z - 700 && lo.z < c.z + 700 && lo.y < 400 && hi.y > -20);
          }
        if (!closeBy) continue;
        meshes.emplace_back();
        meshes.back().Build("mesh", *o);
        meshOwners.push_back(o.get());
      }
      const auto savedPos = app.player->GetPosition();
      int frames = 0, hiddenFrames = 0;
      float worstShare = 0;
      for (int i = 0; i < int(t.links.size()); ++i) {
        if (t.links[i].kind != TraversalKind::Crawl) continue;
        const auto L = t.links[i];
        for (bool reverse : {false, true}) {
          const Vector3 from = reverse ? L.end : L.start;
          Vector3 dir = (reverse ? L.start : L.end) - from; dir.y = 0; dir = dir / (std::max)(dir.Length(), .001f);
          const float yaw = std::atan2(dir.x, dir.z) * 57.2958f;
          app.player->SetMode(PlayerMode::Moving);
          app.player->Teleport(from - dir * 40);
          app.player->SetYaw(yaw);
          app.orbit->Reset(app.player->GetPosition() + Vector3{0, app.config.cameraAimHeight, 0}, yaw, app.config);
          for (int f = 0; f < 120; ++f) app.Present(1.f / 120);
          app.interactionLatch = {};
          bool began = false; int after = 0, hidden = 0, partial = 0, n = 0;
          for (int f = 0; f < 120 * 20 && after < 240; ++f) {
            PrototypeCommand c;
            if (!began) c.interact = app.SelectInteraction().kind == BabyDollApplication::InteractionKind::Traversal;
            else if (!t.IsActive()) ++after;
            app.Simulate(c, 1.f / 120);
            (void)app.world->GetPhysicsScene().Update(1.f / 120);
            app.Present(1.f / 120);
            const bool pressed = began || c.interact;
            began = began || t.IsActive();
            if (!pressed && !began) continue;
            // Shown: most of the doll's body points are inside the picture and not
            // behind art, and the doll is not hidden for a camera inside it.
            const auto view = app.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix();
            const auto cam = view.TransformPoint({});
            Vector3 forward = view.TransformPoint({0, 0, 1}) - cam, up = view.TransformPoint({0, 1, 0}) - cam, right = view.TransformPoint({1, 0, 0}) - cam;
            forward = forward / (std::max)(forward.Length(), .001f); up = up / (std::max)(up.Length(), .001f); right = right / (std::max)(right.Length(), .001f);
            const float tanV = std::tan(app.camera->GetVerticalFovDegrees() * .5f * .01745329f) * .97f, tanH = tanV * 16.f / 9.f;
            const auto p = app.player->GetPosition();
            const float top = t.IsActive() ? 45.f : 120.f;
            Vector3 side{dir.z, 0, -dir.x};
            int shown = 0, behind = 0;
            for (const Vector3 o : {Vector3{0, top * .5f, 0}, Vector3{0, top, 0}, Vector3{0, 8, 0}, side * 22 + Vector3{0, top * .5f, 0}, side * -22 + Vector3{0, top * .5f, 0}, dir * 25 + Vector3{0, top * .4f, 0}, dir * -25 + Vector3{0, top * .4f, 0}}) {
              const Vector3 target = p + o, rel = target - cam;
              const float z = rel.Dot(forward);
              const bool inFrame = z > 5 && std::abs(rel.Dot(up)) <= z * tanV && std::abs(rel.Dot(right)) <= z * tanH;
              Vector3 d = rel; const float len = d.Length(); d = d / (std::max)(len, .001f);
              bool cut = false;
              for (std::size_t mi = 0; mi < meshes.size(); ++mi)
                cut = cut || (meshOwners[mi]->IsActiveInHierarchy() && meshes[mi].Clip(cam, d, len, 0) < len - 8);
              behind += cut;
              shown += inFrame && !cut;
            }
            const bool visible = shown >= 4 && !app.characterHiddenByCamera;
            ++n; hidden += !visible; partial += behind > 0;
          }
          std::printf("  crawl camera %d %s: doll not shown in %d of %d frames (%d with some art in front)\n", i, reverse ? "back" : "forth", hidden, n, partial);
          frames += n; hiddenFrames += hidden;
          worstShare = (std::max)(worstShare, n > 0 ? float(hidden) / n : 1.f);
          t.Reset();
          app.player->SetMode(PlayerMode::Moving);
        }
      }
      app.player->Teleport(savedPos);
      for (int f = 0; f < 240; ++f) app.Present(1.f / 120);
      s.Check(frames > 0 && worstShare <= .05f, "pressing use, crawling, coming out and 2 s after: the doll is on screen and not behind art (each passage, both ways, <=5% of frames)");
    }
    {
      // Entering the lounge sends Stitch (patrol 1f.loop) and the objective guide
      // across the whole floor. Those first routes ran inside one frame (100-250 ms
      // hitch); the grid links are now built at load, so a fresh route is cheap.
      const auto stitchFloor = LayerNavigation::AgentFloor(app.space, 0, app.config.monsterRadius);
      double worst = 0;
      // Stitch/player around the lounge door; targets: staff room (still locked
      // here, so unreachable: asked twice, the second must fail at once), the
      // lounge and the exhibition hall.
      const Vector3 from[] = {{-2150, 0, 4200}, {-1950, 0, 4900}, {-1500, 0, 5450}, {-2100, 0, 4300}};
      const Vector3 to[] = {{-822, 0, 5773}, {-1500, 0, 5450}, {-2000, 0, 3300}, {-850, 0, 5800}};
      for (const auto &a : from)
        for (const auto &b : to) {
          const auto t0 = std::chrono::steady_clock::now();
          const auto ps = stitchFloor.FindPath(a, b, app.config.monsterRadius + (app.config.monsterRadius < 60 ? 0.f : 12.f), 296);
          const auto t1 = std::chrono::steady_clock::now();
          const auto pg = app.space.FindPath(a + Vector3{7, 0, 3}, b, app.config.playerRadius, app.config.playerHeight);
          const auto t2 = std::chrono::steady_clock::now();
          const double ms1 = std::chrono::duration<double, std::milli>(t1 - t0).count(), ms2 = std::chrono::duration<double, std::milli>(t2 - t1).count();
          if (&a != &from[0]) // the first start pays the one-off sealed-area scan
            worst = (std::max)(worst, (std::max)(ms1, ms2));
        }
      std::printf("  slowest fresh route around the lounge after the first: %.1f ms\n", worst);
      s.Check(worst < 25, "a first Stitch/guide route across 1F (lounge entry) stays under 25 ms after the first, no frame hitch");
      bool mealHides = false, mealPresent = false;
      if (auto *binding = app.ScenarioBinding("L1:lv7ns26lrwbqc")) { mealPresent = true; mealHides = binding->table >= 0; }
      for (const auto &item : app.contentScene->document.items)
        mealPresent = mealPresent || item.designID == "L1:lv7ns26lrwbqc";
      std::printf("  staff-card desk: present %d hides %d\n", int(mealPresent), int(mealHides));
      s.Check(mealPresent && !mealHides, "the lounge staff-card desk is a plain desk (keeps its story ID, no hiding)");
      // The two ornate display tables in the main hall are hiding spots: walking
      // up to one and pressing use hides the doll, pressing again comes out.
      {
        const Vector3 keep = app.player->GetPosition();
        int hallHides = 0;
        for (const char *id : {"L1:hallhidewest", "L1:hallhideeast"}) {
          auto *binding = app.ScenarioBinding(id);
          if (!binding || binding->table < 0) { std::printf("  hall table %s: no hiding binding\n", id); continue; }
          const Matrix4x4 m = binding->item.transform.ToMatrix();
          const Vector3 entry = m.TransformPoint(binding->item.entryPoint), middle = m.TransformPoint(binding->item.hidePoint);
          app.TeleportForTest({entry.x, 0, entry.z});
          bool hidden = false, out = false;
          for (int f = 0; f < 120 * 4 && !out; ++f) {
            const Vector3 eye = app.camera->GetGameObject()->GetComponent<TransformComponent>()->GetPosition();
            const Vector3 d = middle + Vector3{0, 40, 0} - eye;
            app.orbit->ApplyRemoteLook(std::atan2(d.x, d.z) * 57.2957795f, std::clamp(std::atan2(-d.y, std::hypot(d.x, d.z)) * 57.2957795f, -45.f, 65.f));
            PrototypeCommand c;
            const auto sel = app.SelectInteraction();
            const bool mine = sel.kind == BabyDollApplication::InteractionKind::Table && sel.index == binding->table;
            // Hiding takes use held down (as a player does); a second press comes out.
            c.interactHeld = !hidden && mine;
            c.interact = f % 30 == 0 && ((!hidden && mine && app.player->GetMode() == PlayerMode::Moving) || (hidden && app.player->GetMode() == PlayerMode::Hidden));
            app.Simulate(c, 1.f / 120);
            (void)app.world->GetPhysicsScene().Update(1.f / 120);
            app.Present(1.f / 120);
            hidden = hidden || app.player->GetMode() == PlayerMode::Hidden;
            out = hidden && app.player->GetMode() == PlayerMode::Moving;
          }
          std::printf("  hall table %s: hides %d comes out %d\n", id, int(hidden), int(out));
          hallHides += hidden && out;
        }
        app.player->SetMode(PlayerMode::Moving);
        app.TeleportForTest(keep);
        s.Check(hallHides == 2, "both main hall display tables are hiding spots (use hides the doll, use again comes out)");
      }
      {
        const auto *ring = app.soundRing ? app.soundRing->GetComponent<SoundRingAppearanceComponent>() : nullptr;
        s.Check(ring && std::abs(ring->maxRadius - 400.f) < .5f, "the player's sound ring is drawn out to 4 m at most");
      }
      {
        // Lighting is RenderMap's every run: Stitch walking past a light does
        // not dim it (only scripted lights-out does), and the one sky light the
        // renderer uses is RenderMap's HDR one.
        int fixedLamps = 0, kept = 0;
        for (ProximityLightComponent *lamp : app.lamps) {
          if (!lamp || lamp->GetReactToStitch()) continue;
          ++fixedLamps;
          const Vector3 at = lamp->GetGameObject()->GetComponent<TransformComponent>()->GetWorldPosition();
          lamp->Step(at, 2.0f, true, app.config);
          kept += !lamp->IsDark() && std::abs(lamp->GetOutputIntensity() - lamp->GetBaseIntensity()) < .001f;
          lamp->Reset();
        }
        int skies = 0; float skyIntensity = -1;
        for (const auto &o : app.world->GetGameObjects())
          if (const auto *sky = o->GetComponent<SkyLightComponent>(); sky && sky->IsEnabled() && o->IsActiveInHierarchy()) { ++skies; skyIntensity = sky->GetIntensity(); }
        std::printf("  lights: %d fixed (%d unchanged next to Stitch), %d active sky light(s), intensity %.2f\n", fixedLamps, kept, skies, skyIntensity);
        s.Check(fixedLamps >= 63 && kept == fixedLamps && skies == 1 && std::abs(skyIntensity - .1f) < .001f,
                "1F lighting stays as RenderMap set it: Stitch nearby does not dim lights, one sky light (RenderMap HDR 0.1)");
      }
      // The staff card lies on that desk. Interaction needs a clear sight line
      // from the player's chest to the card, so the desk's collision must stay
      // below the card, and a player beside the desk must be able to pick it up.
      int cardReach = 0, cardSpots = 0;
      if (auto *card = app.ScenarioBinding("L1:lvab69m64p2g1")) {
        const Vector3 at = card->item.transform.ToMatrix().TransformPoint(card->item.collisionOffset);
        for (int k = 0; k < 16; ++k) {
          const float a = k * 22.5f * 3.14159265f / 180.f;
          const Vector3 stand{at.x + std::sin(a) * 85.f, 0, at.z + std::cos(a) * 85.f};
          if (!app.space.IsFree(stand, app.config.playerRadius, app.config.playerHeight)) continue;
          ++cardSpots;
          Vector3 toward{at.x - stand.x, 0, at.z - stand.z};
          toward = toward / (std::max)(toward.Length(), .001f);
          // What the game tests: the card's own interaction point (not its art), the
          // same sight line from the chest, the player inside the card's box.
          const bool inBox = InteractionVolumes::Contains(card->item, stand);
          const Vector3 point = ContentInteractionPoint(*card, stand);
          if (inBox && InteractionAssist::Score(app.space, stand, toward, point, card->item.interactionRadius, 45, card->obstacle, {}, app.config.playerHeight, true))
            ++cardReach;
        }
        std::printf("  staff card on the desk: reachable from %d of %d free spots around it\n", cardReach, cardSpots);
      }
      s.Check(cardReach >= 3, "the staff card on the lounge desk can be picked up from beside the desk");
    }
    {
      // Each crawl passage is entered the way a player does it: standing at a mouth,
      // looking along it, pressing interact. The crawl must reach the far mouth
      // (generated collision must not fill the opening, or the crawl turns back).
      auto &t = *app.traversal;
      const auto savedPos = app.player->GetPosition();
      bool all = true; int tried = 0;
      for (int i = 0; i < int(t.links.size()); ++i) {
        if (t.links[i].kind != TraversalKind::Crawl) continue;
        const auto L = t.links[i];
        for (bool reverse : {false, true}) {
          const Vector3 from = reverse ? L.end : L.start, to = reverse ? L.start : L.end;
          Vector3 dir = to - from; dir.y = 0; dir = dir / (std::max)(dir.Length(), .001f);
          const float yaw = std::atan2(dir.x, dir.z) * 57.2958f;
          app.player->SetMode(PlayerMode::Moving);
          app.player->Teleport(from - dir * 40);
          app.player->SetYaw(yaw);
          app.orbit->Reset(app.player->GetPosition() + Vector3{0, app.config.cameraAimHeight, 0}, yaw, app.config);
          app.interactionLatch = {};
          bool began = false;
          for (int f = 0; f < 120 * 15; ++f) {
            PrototypeCommand c;
            app.orbit->Present(*app.camera, app.player->GetPosition() + Vector3{0, app.config.cameraAimHeight, 0}, 0, 1.f / 120, app.config, app.space, false);
            if (!t.IsActive() && !began) c.interact = app.SelectInteraction().kind == BabyDollApplication::InteractionKind::Traversal;
            else if (!t.IsActive()) break;
            began = began || t.IsActive();
            app.Simulate(c, 1.f / 120);
            (void)app.world->GetPhysicsScene().Update(1.f / 120);
          }
          const auto p = app.player->GetPosition();
          const bool ok = began && !t.IsActive() && PrototypeMath::Distance(p, to) < 60;
          std::printf("  crawl %d %s: began=%d end (%.0f, %.0f, %.0f) %s\n", i, reverse ? "back" : "forth", int(began), p.x, p.y, p.z, ok ? "ok" : "FAILED");
          all = all && ok; ++tried;
          t.Reset();
        }
      }
      app.player->SetMode(PlayerMode::Moving);
      app.player->Teleport(savedPos);
      s.Check(all && tried > 0, "every 1F crawl passage is entered at a mouth and crawled to the far end");
    }
    {
      // Small rooms: art (lintels, lockers, partitions) must not sit between the
      // camera and the player. Sample the restrooms and count hidden views.
      std::vector<CameraCeiling> meshes;
      const Vector3 roomLo{-2400, -10, 1300}, roomHi{-1500, 400, 2450};
      for (const auto &o : app.world->GetGameObjects()) {
        const auto *mc = o->GetComponent<StaticMeshComponent>();
        const auto *tc = o->GetComponent<TransformComponent>();
        if (!mc || !tc || !mc->GetStaticMesh() || !o->IsActiveInHierarchy()) continue;
        const auto m = tc->GetWorldMatrix();
        Vector3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
        for (const auto &v : mc->GetStaticMesh()->vertices) {
          const auto w = m.TransformPoint(v.position);
          lo = {(std::min)(lo.x, w.x), (std::min)(lo.y, w.y), (std::min)(lo.z, w.z)};
          hi = {(std::max)(hi.x, w.x), (std::max)(hi.y, w.y), (std::max)(hi.z, w.z)};
        }
        if (hi.x < roomLo.x || lo.x > roomHi.x || hi.z < roomLo.z || lo.z > roomHi.z || hi.y < roomLo.y || lo.y > roomHi.y) continue;
        meshes.emplace_back();
        meshes.back().Build("mesh", *o);
      }
      const auto savedPos = app.player->GetPosition();
      int samples = 0, hidden = 0;
      for (float z = 1450; z <= 2400; z += 60)
        for (float x = -2300; x <= -1600; x += 60) {
          const Vector3 at{x, 0, z};
          if (!app.space.IsFree(at, app.config.playerRadius, app.config.playerHeight) || !app.space.GroundHeight(at, 0)) continue;
          for (float yaw = 0; yaw < 360; yaw += 45) {
            app.player->Teleport(at);
            const Vector3 aim = at + Vector3{0, app.config.cameraAimHeight, 0};
            app.orbit->Reset(aim, yaw, app.config);
            for (int f = 0; f < 60; ++f) app.orbit->Present(*app.camera, aim, 0, 1.f / 60, app.config, app.space, false);
            const auto cam = app.camera->GetGameObject()->GetComponent<TransformComponent>()->GetWorldMatrix().TransformPoint({});
            ++samples;
            bool any = false;
            for (const Vector3 target : {at + Vector3{0, 140, 0}, at + Vector3{0, 70, 0}}) {
              Vector3 d = target - cam; const float len = d.Length(); d = d / len;
              for (const auto &mm : meshes) any = any || mm.Clip(cam, d, len, 0) < len - 25;
            }
            hidden += any;
          }
        }
      app.player->Teleport(savedPos);
      std::printf("  restroom camera: %d of %d views hide the player behind art\n", hidden, samples);
      s.Check(samples > 100 && hidden * 10 <= samples, "in the restrooms the camera rarely ends up behind art (<=10% of views)");
    }
    {
      // Indoors the camera stays under the ceiling art (CameraCeilingComponent)
      // and keeps its distance: a steep look-down is limited to the pitch that
      // fits under the storage room's beams (y 374) instead of the arm being
      // cut short against the player's head.
      const auto home = app.player->GetPosition();
      app.player->Teleport({90, 0, 450});
      const Vector3 aim = app.player->GetPosition() + Vector3{0, app.config.cameraAimHeight, 0};
      app.orbit->Reset(aim, 180, app.config);
      app.orbit->ApplyRemoteLook(180, 60);
      for (int frame = 0; frame < 120; ++frame)
        app.orbit->Present(*app.camera, aim, 0, 1.f / 60, app.config, app.space, false);
      const auto c = app.orbit->GetPosition();
      std::printf("  storage camera (%.0f, %.0f, %.0f) arm %.0f pitch %.1f (asked 60)\n", c.x, c.y, c.z, app.orbit->GetArmLength(),
                  app.orbit->GetPresentedPitch());
      s.Check(c.y < 374 && app.orbit->GetArmLength() > 250 && app.orbit->GetPresentedPitch() < 60,
              "indoors the camera stays under the ceiling and keeps its distance");
      app.player->Teleport(home);
    }
    {
      // TRG01_04 / TRG01_08 walks: Stitch leaves the glass elevator (its
      // locked door swings open for him), reaches the radio on its console
      // top, then the barricade and, once it is broken, the hide table.
      auto &sc = *app.levelScenario;
      const auto saved = sc.flags;
      const auto running = [&] {
        return std::any_of(sc.runs.begin(), sc.runs.end(), [](const auto &r) { return r.source == "start.test"; });
      };
      const auto walk = [&](std::vector<std::string> lines, const char *target, const char *what) {
        sc.runs.push_back({"start.test", std::move(lines)});
        for (int frame = 0; frame < 120 * 25 && (running() || sc.moving); ++frame)
          app.Simulate({}, 1.f / 120);
        const auto *goal = sc.Find(target);
        Vector3 gap = goal ? goal->transform.position - app.brain->GetPosition() : Vector3{};
        gap.y = 0;
        const auto m = app.brain->GetPosition();
        std::printf("  Stitch -> %s: (%.0f, %.0f, %.0f), %.0f cm away\n", target, m.x, m.y, m.z, gap.Length());
        s.Check(goal && !sc.moving && !sc.Flag("movement.failed") && gap.Length() < 150, what);
      };
      walk({"spawn|monster.1", "move|radio.target"}, "radio.target", "Stitch walks out of the 1F elevator to the radio");
      walk({"move|barricade.approach"}, "barricade.approach", "Stitch walks from the radio to the barricade");
      walk({"break|barricade", "move|break.table.approach"}, "break.table.approach",
           "Stitch breaks the barricade and walks to the hide table");
      std::erase_if(sc.runs, [](const auto &r) { return r.source == "start.test"; });
      sc.flags = saved;
      sc.moving = sc.scriptMonster = sc.visible = false;
      if (const auto *home = sc.Find("monster.1"))
        app.brain->Reset(home->transform.position);
    }
    const LevelTransitionComponent *transition = nullptr;
    for (const auto &object : app.world->GetGameObjects())
      if (auto *t = object->GetComponent<LevelTransitionComponent>())
        transition = t;
    s.Check(transition && transition->targetLevel == "Game/Content/Maps/L_B1F_Factory.level.json" && transition->arrivalID == "b1.start",
            "1F has a Level Transition (engine trigger) to B1F at the stairs");
    // From the top of the stairs, without any story flag: just walk down.
    app.player->Teleport({-210, 0, 5148}); // RenderMap 1F: top of the basement stairs, descending east
    app.player->SetYaw(90);
    app.orbit->Reset(app.player->GetPosition() + Vector3{0, app.config.cameraAimHeight, 0}, 90, app.config);
    s.stairsWalk = 0;
  }
  if (s.test && s.frames == 1200)
    s.Check(false, "walking down the 1F stairs into the Level Transition loads B1F");
}
void GameStartApplication::OnShutdown() noexcept {
  auto &s = *impl;
  if (s.viewport) {
    s.viewport->ClearCaptures();
    s.viewport->SetRenderTarget(nullptr);
  }
  if (s.context) {
    s.context->SetRunning(false);
    s.context->SetWorld(nullptr);
  }
  PrototypeMap::active = nullptr;
  PrototypeMap::host = nullptr;
  PrototypeMap::onlineLaunch.reset();
}
