#pragma once
// Range numbers of placed sounds for the editor display. The "소리 반경"
// component visualizer (InteractionVolumeVisualizer.cpp) puts a speaker icon on
// every ObjectSoundEventComponent and SoundEmitterContentComponent object and,
// while that object is selected, draws these ranges as circles:
//  - Red circle: how far Stitch hears it (ObjectSoundEventComponent radius,
//    unless the row is "Ignore" or "ignore radius").
//  - Blue circle: how far the player hears it (the cue's maxDistanceCm in
//    Config/AudioCues.json, or an Ambient Sound's maxDistance). 2D cues and
//    cues without a max distance have no blue circle.
// Nothing here is saved or changes how a sound plays.
#include "ObjectSoundAuthoring.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include <filesystem>
#include <fstream>
#include <rapidjson/document.h>
#include <string>
#include <unordered_map>

namespace SoundAuthoring {
struct Ranges {
  float hearing = 0; // Stitch, cm (0 = none)
  float audible = 0; // player, cm (0 = none)
};

// sfxID -> max audible distance of spatial cues (0 when 2D or unbounded).
inline const std::unordered_map<std::string, float> &CueAudible() {
  static std::unordered_map<std::string, float> cues;
  static bool loaded = false;
  if (loaded)
    return cues;
  loaded = true;
  std::filesystem::path path;
  if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/AudioCues.json", path))
    return cues;
  std::ifstream file(path);
  const std::string json((std::istreambuf_iterator<char>(file)), {});
  rapidjson::Document document;
  document.Parse(json.c_str());
  if (document.HasParseError() || !document.IsObject())
    return cues;
  for (auto m = document.MemberBegin(); m != document.MemberEnd(); ++m) {
    const auto &row = m->value;
    if (!row.IsObject())
      continue;
    const bool spatial = row.HasMember("spatial") && row["spatial"].IsBool() && row["spatial"].GetBool();
    const float max = row.HasMember("maxDistanceCm") && row["maxDistanceCm"].IsNumber() ? row["maxDistanceCm"].GetFloat() : 0.f;
    cues[m->name.GetString()] = spatial ? max : 0.f;
  }
  return cues;
}

inline Ranges RangesOf(const Component &source) {
  Ranges r;
  if (const auto *row = dynamic_cast<const ObjectSoundEventComponent *>(&source)) {
    if (row->enabled && row->reaction != 2 && !row->ignoreRadius)
      r.hearing = row->radius;
    const auto &cues = CueAudible();
    if (const auto found = cues.find(row->sfxID); found != cues.end())
      r.audible = found->second;
  } else if (const auto *emitter = dynamic_cast<const PrototypePlacementComponent *>(&source);
             emitter && emitter->item.kind == ContentKind::Sound) {
    r.audible = emitter->item.maxDistance;
  }
  return r;
}
} // namespace SoundAuthoring
