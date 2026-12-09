#include "PlayerUi.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <rapidjson/document.h>
PlayerUi::PlayerUi() {
  shade = hud.AddImage();
  title = hud.AddText(108, true);
  notice = hud.AddText(20);
  hint = hud.AddText(20);
  for (auto &r : rows)
    r = hud.AddText();
  for (auto &k : keys)
    k = hud.AddImage();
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
  if (!d.IsObject())
    return;
  if (d.HasMember("volume") && d["volume"].IsNumber())
    volume = std::clamp(d["volume"].GetFloat(), 0.f, 1.f);
  if (d.HasMember("sensitivity") && d["sensitivity"].IsNumber()) {
    float v = d["sensitivity"].GetFloat();
    if (std::isfinite(v))
      sensitivity = std::clamp(v, .01f, 1.f);
  }
  if (d.HasMember("disableAssist") && d["disableAssist"].IsBool())
    disableAssist = d["disableAssist"].GetBool();
  if (d.HasMember("soloControls") && d["soloControls"].IsBool())
    soloControls = d["soloControls"].GetBool();
  if (d.HasMember("soloWasd") && d["soloWasd"].IsBool())
    soloWasd = d["soloWasd"].GetBool();
}
bool PlayerUi::Save() const {
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath(settingsPath, path))
    return false;
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (ec)
    return false;
  auto temp = path;
  temp += ".tmp";
  {
    std::ofstream f(temp, std::ios::trunc);
    f << "{\"volume\":" << volume << ",\"sensitivity\":" << sensitivity
      << ",\"disableAssist\":" << (disableAssist ? "true" : "false")
      << ",\"soloControls\":" << (soloControls ? "true" : "false")
      << ",\"soloWasd\":" << (soloWasd ? "true" : "false") << "}";
    if (!f)
      return false;
  }
  std::filesystem::copy_file(
      temp, path, std::filesystem::copy_options::overwrite_existing, ec);
  std::filesystem::remove(temp);
  return !ec;
}
