#include "PlayerUi.h"
#include "Core/FileHelper.h"
#include "DisplaySettings.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <utility>
#include <rapidjson/document.h>
#include <sstream>
PlayerUi::PlayerUi() {
  levelFadeShade = levelFade.AddImage();
  levelFadeText = levelFade.AddText(20);
  deathTitle = levelFade.AddText(72, true);
  deathText = levelFade.AddText(24);
  shade = hud.AddImage();
  title = hud.AddText(108, true);
  notice = hud.AddText(20);
  hint = hud.AddText(20);
  for (auto &r : rows)
    r = hud.AddText();
  for (auto &v : values)
    v = hud.AddText();
  for (auto &t : tabs)
    t = hud.AddText();
  for (auto &g : groups)
    g = hud.AddText(20);
  tabLine = hud.AddImage();
  for (auto &k : keys)
    k = hud.AddImage();
  for (auto &label : keyLabels)
    label = hud.AddText(20);
  for (auto &v : sliderTracks)
    v = hud.AddImage();
  for (auto &v : sliderHandles)
    v = hud.AddImage();
}
void PlayerUi::Load() {
  if (loaded)
    return;
  loaded = true;
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath(settingsPath, path))
    return;
  std::ifstream f(path);
  std::string json((std::istreambuf_iterator<char>(f)), {});
  rapidjson::Document d;
  d.Parse(json.c_str());
  if (d.HasParseError() || !d.IsObject())
    return;
  if (d.HasMember("volume") && d["volume"].IsNumber())
    volume = std::clamp(d["volume"].GetFloat(), 0.f, 1.f);
  for (auto [key, value] : {std::pair{"musicVolume", &musicVolume}, std::pair{"effectsVolume", &effectsVolume}})
    if (d.HasMember(key) && d[key].IsNumber() && std::isfinite(d[key].GetFloat()))
      *value = std::clamp(d[key].GetFloat(), 0.f, 2.f);
  if (d.HasMember("brightness") && d["brightness"].IsNumber()) {
    const float v = d["brightness"].GetFloat();
    if (std::isfinite(v))
      brightness = std::clamp(v, DisplaySettings::MinDisplayGamma,
                              DisplaySettings::MaxDisplayGamma);
  }
  if (d.HasMember("sensitivity") && d["sensitivity"].IsNumber()) {
    float v = d["sensitivity"].GetFloat();
    if (std::isfinite(v))
      sensitivity = std::clamp(v, .01f, 1.f);
  }
  if (d.HasMember("disableAssist") && d["disableAssist"].IsBool())
    disableAssist = d["disableAssist"].GetBool();
  if (d.HasMember("easyMinigame") && d["easyMinigame"].IsBool())
    easyMinigame = d["easyMinigame"].GetBool();
  if (d.HasMember("soloControls") && d["soloControls"].IsBool())
    soloControls = d["soloControls"].GetBool();
  if (d.HasMember("soloWasd") && d["soloWasd"].IsBool())
    soloWasd = d["soloWasd"].GetBool();
  if (d.HasMember("heartMonitor") && d["heartMonitor"].IsBool())
    heartMonitor = d["heartMonitor"].GetBool();
  if (d.HasMember("heartVisual") && d["heartVisual"].IsBool())
    heartVisual = d["heartVisual"].GetBool();
  if (d.HasMember("heartSound") && d["heartSound"].IsBool())
    heartSound = d["heartSound"].GetBool();
  if (d.HasMember("mistakeFlash") && d["mistakeFlash"].IsBool())
    mistakeFlash = d["mistakeFlash"].GetBool();
  if (d.HasMember("rearCam") && d["rearCam"].IsBool())
    rearCam = d["rearCam"].GetBool();
  if (d.HasMember("stitchRedLight") && d["stitchRedLight"].IsBool())
    stitchRedLight = d["stitchRedLight"].GetBool();
  if (d.HasMember("playerFur") && d["playerFur"].IsBool())
    playerFur = d["playerFur"].GetBool();
  if (d.HasMember("stitchFur") && d["stitchFur"].IsBool())
    stitchFur = d["stitchFur"].GetBool();
  if (d.HasMember("smashShake") && d["smashShake"].IsBool())
    smashShake = d["smashShake"].GetBool();
  if (d.HasMember("invertY") && d["invertY"].IsBool())
    invertY = d["invertY"].GetBool();
  if (d.HasMember("footHint") && d["footHint"].IsBool())
    footHint = d["footHint"].GetBool();
  if (d.HasMember("soundRingOcclusion") && d["soundRingOcclusion"].IsInt())
    soundRingOcclusion = std::clamp(d["soundRingOcclusion"].GetInt(), 0, 3);
  if (d.HasMember("borderlessWindow") && d["borderlessWindow"].IsBool())
    borderlessWindow = d["borderlessWindow"].GetBool();
  if (d.HasMember("windowSize") && d["windowSize"].IsArray() &&
      d["windowSize"].Size() == 2 && d["windowSize"][0].IsInt() &&
      d["windowSize"][1].IsInt()) {
    const int w = d["windowSize"][0].GetInt(), h = d["windowSize"][1].GetInt();
    windowSize = w > 0 && h > 0 ? std::array<int, 2>{w, h} : std::array<int, 2>{0, 0};
  } else if (d.HasMember("resolution") && d["resolution"].IsInt())
    windowSize = LegacyResolutions[std::clamp(
        d["resolution"].GetInt(), 0, int(LegacyResolutions.size()) - 1)];
  if (d.HasMember("keyBindings") && d["keyBindings"].IsArray() &&
      d["keyBindings"].Size() == GameKeyBindings::Count) {
    GameKeyBindings next;
    bool valid = true;
    for (int i = 0; i < GameKeyBindings::Count; ++i) {
      const auto &key = d["keyBindings"][i];
      if (!key.IsInt() || key.GetInt() <= 0 ||
          key.GetInt() >= int(Key::Count)) {
        valid = false;
        break;
      }
      next.values[i] = static_cast<Key>(key.GetInt());
    }
    if (valid && next.Valid())
      bindings = next;
  }
}
bool PlayerUi::Save() const {
  if (!std::isfinite(musicVolume) || !std::isfinite(effectsVolume) || musicVolume < 0 ||
      musicVolume > 2 || effectsVolume < 0 || effectsVolume > 2)
    return false;
  if (!std::isfinite(volume) || !std::isfinite(sensitivity) ||
      !bindings.Valid() || volume < 0 || volume > 1 || sensitivity < .01f ||
      sensitivity > 1 || windowSize[0] < 0 ||
      windowSize[1] < 0 || soundRingOcclusion < 0 ||
      soundRingOcclusion > 3)
    return false;
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath(settingsPath, path))
    return false;
  std::ostringstream f;
  f.imbue(std::locale::classic());
  f << "{\"volume\":" << volume << ",\"musicVolume\":" << musicVolume
    << ",\"effectsVolume\":" << effectsVolume << ",\"sensitivity\":" << sensitivity
    << ",\"disableAssist\":" << (disableAssist ? "true" : "false")
    << ",\"easyMinigame\":" << (easyMinigame ? "true" : "false")
    << ",\"soloControls\":" << (soloControls ? "true" : "false")
    << ",\"soloWasd\":" << (soloWasd ? "true" : "false")
    << ",\"heartMonitor\":" << (heartMonitor ? "true" : "false")
    << ",\"heartVisual\":" << (heartVisual ? "true" : "false")
    << ",\"heartSound\":" << (heartSound ? "true" : "false")
    << ",\"mistakeFlash\":" << (mistakeFlash ? "true" : "false")
    << ",\"rearCam\":" << (rearCam ? "true" : "false")
    << ",\"stitchRedLight\":" << (stitchRedLight ? "true" : "false")
    << ",\"playerFur\":" << (playerFur ? "true" : "false")
    << ",\"stitchFur\":" << (stitchFur ? "true" : "false")
    << ",\"smashShake\":" << (smashShake ? "true" : "false")
    << ",\"invertY\":" << (invertY ? "true" : "false")
    << ",\"footHint\":" << (footHint ? "true" : "false")
    << ",\"soundRingOcclusion\":" << soundRingOcclusion
    << ",\"borderlessWindow\":" << (borderlessWindow ? "true" : "false")
    << ",\"windowSize\":[" << windowSize[0] << ',' << windowSize[1]
    << "],\"brightness\":" << brightness
    << ",\"keyBindings\":[";
  for (int i = 0; i < GameKeyBindings::Count; ++i) {
    if (i)
      f << ',';
    f << int(bindings.values[i]);
  }
  f << "]}";
  return f && FileHelper::WriteAllText(path, f.str());
}
