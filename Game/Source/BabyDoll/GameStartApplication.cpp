#include "GameStartApplication.h"
#include "Engine.h"
#include "Paths.h"
#include "Scene/LevelLoader.h"
#include "Viewport.h"
#include "World.h"
#include "WorldContext.h"
#include <imgui.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace {
// The story runs on Level_Main: 1F and B1F in one map (the stairs move the player down).
constexpr const char *FirstFloorMap = "Game/Content/Maps/Level_Main.level.json";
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
  bool Load(const std::string &level) {
    std::filesystem::path path;
    context->SetWorld(std::make_unique<World>(WorldType::Game));
    return Paths::GetAbsolutePath(level, path) && LoadLevel(path, *context->GetWorld());
  }
};
GameStartApplication::GameStartApplication() : impl(std::make_unique<Impl>()) {}
GameStartApplication::~GameStartApplication() = default;
bool GameStartApplication::OnInitialize(Engine &engine) {
  auto &s = *impl;
  s.engine = &engine;
  // 창 전체가 게임 화면이므로 게임 설정 메뉴가 창 모드 해상도를 바꿀 수 있게 한다.
  engine.SetDisplaySettingsAllowed(true);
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
}
void GameStartApplication::OnShutdown() noexcept {
  auto &s = *impl;
  if (s.context) {
    s.context->UnsubscribeWorldReplacing(s.replacingSubscription);
    s.context->SetRunning(false);
    s.context->SetWorld(nullptr);
  }
  if (s.engine)
    s.engine->SetDisplaySettingsAllowed(false);
}
