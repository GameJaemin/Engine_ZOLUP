#include "GameStartApplication.h"
#include "BabyDollApplication.h"
#include "Engine.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "Scene/LevelLoader.h"
#include "Viewport.h"
#include "World.h"
#include "WorldContext.h"
#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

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
  // Saves the floor the Engine opened (World::OpenLevel) for Continue.
  std::uint64_t replacingSubscription = 0;
  BabyDollOnlineLaunch launch;
  // 설정 "화면 모드"를 마지막으로 본 값. 값이 바뀔 때만 창에 적용해 F11 전환을 덮어쓰지 않는다.
  std::optional<bool> appliedBorderless;
  void ApplyWindowSetting() {
    auto *world = context ? context->GetWorld() : nullptr;
    auto *map = world ? PrototypeMap::Find(*world) : nullptr;
    auto *session = map ? map->GetSession() : nullptr;
    const auto borderless = session ? session->BorderlessWindowSetting() : std::nullopt;
    if (!borderless || borderless == appliedBorderless)
      return;
    // 처음 읽을 때는 창 모드 저장값만 적용한다. 기본 시작이 이미 테두리 없는 창이고,
    // --windowed로 연 창은 그대로 둔다.
    if (appliedBorderless || !*borderless)
      engine->SetWindowMode(*borderless ? WindowMode::WindowedFullscreen
                                        : WindowMode::Windowed);
    appliedBorderless = borderless;
  }
  bool Load(const std::string &level) {
    std::filesystem::path path;
    context->SetWorld(std::make_unique<World>(WorldType::Game));
    return Paths::GetAbsolutePath(level, path) && LoadLevel(path, *context->GetWorld());
  }
  explicit Impl(const BabyDollOnlineLaunch &value) : launch(value) {}
};
GameStartApplication::GameStartApplication(const BabyDollOnlineLaunch &launch)
    : impl(std::make_unique<Impl>(launch)) {}
GameStartApplication::~GameStartApplication() = default;
bool GameStartApplication::OnInitialize(Engine &engine) {
  auto &s = *impl;
  s.engine = &engine;
  if (s.launch.host || s.launch.join)
    PrototypeMap::onlineLaunch = s.launch;
  s.context = &engine.CreateWorldContext();
  if (!s.Load(ReadCurrentMap()))
    return false;
  s.replacingSubscription = s.context->SubscribeWorldReplacing([](World &, World &newWorld) {
    if (const auto *request = newWorld.GetOpenRequest())
      WriteCurrentMap(request->levelPath);
  });
  // The map runner's session sets the World's active camera; the stock
  // viewport draws it and the World's widgets straight to the window.
  engine.AddViewport(std::make_unique<Viewport>()).SetWorldContext(s.context);
  return true;
}
void GameStartApplication::OnGui() {
  auto &s = *impl;
  if (ImGui::IsKeyPressed(ImGuiKey_F11, false)) {
    const bool windowed = s.engine->GetWindowMode() == WindowMode::Windowed;
    s.engine->SetWindowMode(windowed ? WindowMode::WindowedFullscreen
                                     : WindowMode::Windowed);
  }
  s.ApplyWindowSetting();
}
void GameStartApplication::OnShutdown() noexcept {
  auto &s = *impl;
  if (s.context) {
    s.context->UnsubscribeWorldReplacing(s.replacingSubscription);
    s.context->SetRunning(false);
    s.context->SetWorld(nullptr);
  }
  PrototypeMap::onlineLaunch.reset();
}
