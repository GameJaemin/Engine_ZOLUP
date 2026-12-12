#pragma once
// Editor display for placed sounds: a speaker icon in the scene view and range
// circles around the sound object.
//  - Icon: SoundIconMarkerComponent is an AudioComponent with no clip, so the
//    stock editor draws its speaker icon (click it to select the sound). It
//    never plays anything.
//  - Red circle: how far Stitch hears it (ObjectSoundEventComponent radius,
//    unless the row is "Ignore" or "ignore radius").
//  - Blue circle: how far the player hears it (the cue's maxDistanceCm in
//    Config/AudioCues.json, or an Ambient Sound's maxDistance). 2D cues and
//    cues without a max distance have no blue circle.
// The circles are editor lines drawn by the icon's component visualizer
// (InteractionVolumeVisualizer.cpp), so the World never holds them and the map
// file holds only the icon. Nothing here changes how a sound plays.
#include "Component/AudioComponent.h"
#include "Reflection/TypeRegistry.h"
#include "GameObject.h"
#include "ObjectSoundAuthoring.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "SoundAuthoringSources.h"
#include "World.h"
#include <filesystem>
#include <fstream>
#include <rapidjson/document.h>
#include <string>
#include <unordered_map>

class SoundIconMarkerComponent final : public AudioComponent {
public:
  bool showRings = true;
};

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

// First registered sound source on the object (the one whose ranges are drawn),
// or nullptr.
inline const Component *FirstSourceOn(const GameObject &object) {
  for (const Component *source : sources)
    if (source->GetGameObject() == &object)
      return source;
  return nullptr;
}

// Adds the speaker icon (saved with the map, like the patrol pins) to every
// sound source in an edit World that has none. Call after the editor UI so undo
// and saves have already run. Returns how many icons it added.
inline int AddMissingIcons() {
  int added = 0;
  const auto now = sources; // adding components may register more
  for (auto *source : now) {
    auto *object = source->GetGameObject();
    if (!object || object->IsPendingDestroy() || !object->GetWorld().IsEditorWorld())
      continue;
    if (object->GetComponent<SoundIconMarkerComponent>())
      continue;
    if (object->AddComponent(std::make_unique<SoundIconMarkerComponent>()))
      ++added;
  }
  return added;
}

inline bool Register(TypeRegistry<Component> &r) {
  if (!r.Register<SoundIconMarkerComponent, AudioComponent>(
          "SoundIconMarkerComponent",
          {.isInternal = true, .description = "소리 아이콘 (에디터 전용 · 재생하지 않음)"}))
    return false;
  return r.AddField<SoundIconMarkerComponent>(
      "showRings", [](const SoundIconMarkerComponent &s) { return s.showRings; },
      [](SoundIconMarkerComponent &s, bool v) { s.showRings = v; },
      {.displayName = "반경 원 표시 (빨강: 스티치가 듣는 반경 / 파랑: 플레이어에게 들리는 거리)"});
}
} // namespace SoundAuthoring
