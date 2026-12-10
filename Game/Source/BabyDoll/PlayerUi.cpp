#include "PlayerUi.h"
#include "Core/FileHelper.h"
#include "Paths.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <rapidjson/document.h>
#include <sstream>
PlayerUi::PlayerUi() {
  shade = hud.AddImage();
  title = hud.AddText(108, true);
  notice = hud.AddText(20);
  hint = hud.AddText(20);
  for (auto &r : rows)
    r = hud.AddText();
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
  if (d.HasMember("resolution") && d["resolution"].IsInt())
    resolution =
        std::clamp(d["resolution"].GetInt(), 0, int(Resolutions.size()) - 1);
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
  if (!std::isfinite(volume) || !std::isfinite(sensitivity) ||
      !bindings.Valid() || volume < 0 || volume > 1 || sensitivity < .01f ||
      sensitivity > 1 || resolution < 0 ||
      resolution >= int(Resolutions.size()))
    return false;
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath(settingsPath, path))
    return false;
  std::ostringstream f;
  f.imbue(std::locale::classic());
  f << "{\"volume\":" << volume << ",\"sensitivity\":" << sensitivity
    << ",\"disableAssist\":" << (disableAssist ? "true" : "false")
    << ",\"soloControls\":" << (soloControls ? "true" : "false")
    << ",\"soloWasd\":" << (soloWasd ? "true" : "false")
    << ",\"resolution\":" << resolution << ",\"keyBindings\":[";
  for (int i = 0; i < GameKeyBindings::Count; ++i) {
    if (i)
      f << ',';
    f << int(bindings.values[i]);
  }
  f << "]}";
  return f && FileHelper::WriteAllText(path, f.str());
}
