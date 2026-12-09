#include "ContentAuthoringTests.h"
#include "Paths.h"
#include "PlayerUi.h"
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
            reloaded.bindings.Use(true) == Key::F,
        "atomic replacement reloads the new settings and bindings");
  const auto valid = read();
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
