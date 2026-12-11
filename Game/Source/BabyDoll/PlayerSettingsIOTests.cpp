#include "ContentAuthoringTests.h"
#include "Paths.h"
#include "PlayerUi.h"
#include "SettingsMenu.h"
#include "SoundRingOcclusion.h"
#include "Renderer/SceneRenderRequest.h"
#include "Renderer/RenderScene.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <fstream>
#include <limits>

void ContentAuthoringTests::CheckPlayerSettingsIO() {
  PlayerUi settings;
  settings.settingsPath = "Intermediate/BabyDoll/Tests/SettingsAtomic-" +
                          std::to_string(GetCurrentProcessId()) + ".json";
  settings.volume = .35f;
  settings.sensitivity = .17f;
  settings.resolution = 2;
  settings.soundRingOcclusion = 2;
  Check(settings.bindings.Assign(GameKeyBindings::SoloUse, Key::F) &&
            settings.Save(),
        "atomic settings writer creates a valid settings file");
  std::filesystem::path path;
  Check(Paths::GetAbsolutePath(settings.settingsPath, path),
        "atomic settings test path resolves");
  const auto read = [&] {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file), {});
  };
  const auto original = read();
  struct Handle {
    HANDLE value;
    ~Handle() {
      if (value != INVALID_HANDLE_VALUE)
        CloseHandle(value);
    }
  };
  {
    Handle locked{CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                              nullptr)};
    Check(locked.value != INVALID_HANDLE_VALUE,
          "settings target can be locked against replacement");
    settings.volume = .8f;
    Check(!settings.Save() && read() == original,
          "failed settings replacement preserves every byte of the previous "
          "file");
  }
  bool leftover = false;
  for (const auto &file :
       std::filesystem::directory_iterator(path.parent_path()))
    leftover |= file.path().filename().wstring().starts_with(
        path.filename().wstring() + L".tmp-");
  Check(!leftover,
        "failed atomic settings save cleans up only its own temporary file");
  Check(settings.Save(),
        "settings replacement succeeds after the target is released");
  PlayerUi reloaded;
  reloaded.settingsPath = settings.settingsPath;
  reloaded.Load();
  Check(std::abs(reloaded.volume - .8f) < .001f && reloaded.resolution == 2 &&
            reloaded.bindings.Use(true) == Key::F && reloaded.soundRingOcclusion == 2,
        "atomic replacement reloads the new settings and bindings");
  const auto valid = read();
  reloaded.soundRingOcclusion = 3;
  for (int style = 0; style < 4; ++style) {
    SettingsMenu::Step(reloaded, SettingsMenu::Item::SoundRingOcclusion, 1);
    Check(reloaded.soundRingOcclusion == style && reloaded.Save(),
          "sound ring style cycles and saves all four choices");
    PlayerUi styleReload;
    styleReload.settingsPath = settings.settingsPath;
    styleReload.Load();
    Check(styleReload.soundRingOcclusion == style,
          "sound ring style survives settings reload");
  }
  // Restore the byte sequence used by the existing atomic-save checks below.
  Check(settings.Save(), "restore settings after ring style checks");
  SettingsMenu::ResetDefaults(reloaded);
  Check(reloaded.soundRingOcclusion == 0 &&
            SettingsMenu::TabOf(SettingsMenu::Item::SoundRingOcclusion) == 1,
        "sound ring defaults to dashed and is available in display settings");
  {
    RenderScene scene;
    SceneRenderRequest request{scene, {}};
    request.camera.nearClipDistance = 10;
    request.camera.farClipDistance = 10000;
    request.camera.verticalFovDegrees = 70;
    AppendSoundRingOcclusion(request, {20, 3, 40}, 400, {.1f, .65f, .72f}, .3f, 3);
    Check(request.postProcessPasses.empty(), "basic ring mode adds no wall overlay pass");
    request.postProcessPasses = {{"Game/Content/BabyDoll/Shaders/ChaseView_PS.hlsl", {.02f, .4f, 7}}};
    AppendSoundRingOcclusion(request, {20, 3, 40}, 400, {.1f, .65f, .72f}, .3f, 3);
    Check(request.postProcessPasses.front().parameters.size() == 3,
          "basic ring mode preserves existing chase effects without an overlay");
    for (int style = 0; style < 3; ++style) {
      request.postProcessPasses = {{"Game/Content/BabyDoll/Shaders/ChaseView_PS.hlsl", {.02f, .4f, 7}}};
      AppendSoundRingOcclusion(request, {20, 3, 40}, 400, {.1f, .65f, .72f}, .3f, style);
      const auto &p = request.postProcessPasses.front().parameters;
      Check(request.postProcessPasses.size() == 1 && p.size() == 28 &&
                p[0] == .02f && p[2] == 7 && p[3] == float(style + 1) &&
                p[7] == 400 && p[19] == 10 && p[23] == 10000,
            "ring styles preserve chase effects and pack camera depth/radius correctly");
    }
  }
  settings.volume = std::numeric_limits<float>::quiet_NaN();
  Check(!settings.Save() && read() == valid,
        "invalid settings values cannot overwrite the last valid file");
  PlayerUi corrupted;
  corrupted.settingsPath = settings.settingsPath + ".corrupt";
  std::filesystem::path corruptPath;
  Paths::GetAbsolutePath(corrupted.settingsPath, corruptPath);
  {
    std::ofstream file(corruptPath);
    file << "{\"volume\":0.2,";
  }
  corrupted.Load();
  Check(corrupted.volume == 1 && corrupted.bindings.Valid(),
        "truncated settings safely load defaults");
  PlayerUi badParent;
  badParent.settingsPath = corrupted.settingsPath + "/Settings.json";
  Check(!badParent.Save() && read() == valid,
        "invalid settings parent leaves the valid settings untouched");
}
