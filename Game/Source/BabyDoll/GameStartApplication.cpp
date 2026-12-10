#include "GameStartApplication.h"
#include "LevelTransitionComponent.h"
#include "OrbitCameraComponent.h"
#include "BabyDollApplication.h"
#include "CheckpointWriter.h"
#include "Engine.h"
#include "GameObject.h"
#include "GamePlayWindow.h"
#include "Paths.h"
#include "PlayerMoveComponent.h"
#include "PlayerUi.h"
#include "PrototypeMapComponent.h"
#include "PrototypeMapViewport.h"
#include "PrototypeTypes.h"
#include "TraversalComponent.h"
#include "Scene/LevelLoader.h"
#include "World.h"
#include "WorldContext.h"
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
  GamePlayWindow display;
  BabyDollOnlineLaunch launch;
  bool fullscreen, test;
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
  explicit Impl(const BabyDollOnlineLaunch &value, bool full, bool check)
      : launch(value), fullscreen(full), test(check) {}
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
                                           bool fullscreen, bool test)
    : impl(std::make_unique<Impl>(launch, fullscreen, test)) {}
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
  if (s.fullscreen && !s.display.IsFullscreen())
    s.display.Enter();
  if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
    s.display.Toggle();
    s.fullscreen = false;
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
      s.Check(!app.paused && app.captured && !app.StartScreenOpen(),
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
    // Floor change: stand in the 1F stairs exit (TRG01_12) once the stairs are open.
    s.Check(app.mapNextLevel == "Game/Content/Maps/L_B1F_Factory.level.json",
            "the game starts on the 1F floor map, which leads to B1F");
    s.CheckPassages(app, "1F");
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
    const LevelTransitionComponent *transition = nullptr;
    for (const auto &object : app.world->GetGameObjects())
      if (auto *t = object->GetComponent<LevelTransitionComponent>())
        transition = t;
    s.Check(transition && transition->targetLevel == "Game/Content/Maps/L_B1F_Factory.level.json" && transition->arrivalID == "b1.start",
            "1F has a Level Transition (engine trigger) to B1F at the stairs");
    // From the top of the stairs, without any story flag: just walk down.
    app.player->Teleport({2560, 0, 6720});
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
  s.display.Restore();
  PrototypeMap::active = nullptr;
  PrototypeMap::host = nullptr;
  PrototypeMap::onlineLaunch.reset();
}
