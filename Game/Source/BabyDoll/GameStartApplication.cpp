#include "GameStartApplication.h"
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
#include "Scene/LevelLoader.h"
#include "World.h"
#include "WorldContext.h"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

struct GameStartApplication::Impl {
  Engine *engine = nullptr;
  WorldContext *context = nullptr;
  PrototypeMapViewport *viewport = nullptr;
  TextureRenderTarget2D bootstrap;
  GamePlayWindow display;
  BabyDollOnlineLaunch launch;
  bool fullscreen, test;
  int frames = 0;
  Vector3 initialPosition;
  explicit Impl(const BabyDollOnlineLaunch &value, bool full, bool check)
      : launch(value), fullscreen(full), test(check) {}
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
  s.context->SetWorld(std::make_unique<World>());
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath("Game/Content/Maps/Map_Prototype.level.json",
                              path) ||
      !LoadLevel(path, *s.context->GetWorld()))
    return false;
  if (!s.bootstrap.Initialize(L"BabyDoll.Start", 1, 1))
    return false;
  auto viewport = std::make_unique<PrototypeMapViewport>();
  s.viewport = viewport.get();
  viewport->SetRenderTarget(&s.bootstrap);
  engine.AddViewport(std::move(viewport));
  return true;
}
void GameStartApplication::OnUpdate(const InputState &input, float) {
  auto &s = *impl;
  auto *map = PrototypeMap::active;
  if (!map)
    return; // Engine begins the loaded World after this first update.
  map->standaloneGame = true;
  map->Prepare();
  if (!map->IsReady())
    throw std::runtime_error("게임 맵을 시작하지 못했습니다.");
  if (s.test) {
    InputState testInput;
    auto &app = *map->GetSession();
    if (s.frames == 0)
      s.initialPosition = app.player->GetPosition();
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
    map->RouteInput(testInput);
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
  auto &app = *map->GetSession();
  const auto *vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->Pos);
  ImGui::SetNextWindowSize(vp->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  ImGui::Begin("BabyDoll", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                   ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoDocking |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);
  const auto size = ImGui::GetContentRegionAvail();
  map->SetWidth((std::max)(1, int(size.x)));
  map->SetHeight((std::max)(1, int(size.y)));
  const auto origin = ImGui::GetCursorScreenPos();
  app.nativeUiRect = {origin.x, origin.y, size.x, size.y};
  if (auto texture = map->GetRenderTarget().FindTextureID())
    ImGui::Image(static_cast<ImTextureID>(texture), size);
  app.OnGui();
  ImGui::End();
  ImGui::PopStyleVar();
  s.viewport->PreparePresentation();
  if (s.test && ++s.frames == 30) {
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
    s.engine->RequestExit();
  }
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
  s.bootstrap.Shutdown();
  s.display.Restore();
  PrototypeMap::active = nullptr;
  PrototypeMap::host = nullptr;
  PrototypeMap::onlineLaunch.reset();
}
