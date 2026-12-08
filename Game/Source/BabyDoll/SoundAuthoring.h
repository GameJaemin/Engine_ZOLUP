#pragma once
// Editor display for placed sounds: a speaker icon in the scene view and range
// rings on the floor plane of the sound object.
//  - Icon: SoundIconMarkerComponent is an AudioComponent with no clip, so the
//    stock editor draws its speaker icon (click it to select the sound). It
//    never plays anything.
//  - Red ring: how far Stitch hears it (ObjectSoundEventComponent radius,
//    unless the row is "Ignore" or "ignore radius").
//  - Blue ring: how far the player hears it (the cue's maxDistanceCm in
//    Config/AudioCues.json, or an Ambient Sound's maxDistance). 2D cues and
//    cues without a max distance have no blue ring.
// The rings are meshes built in code that exist only while the editor draws:
// RefreshAll adds them after the editor UI, HideRings removes them before the
// next update. Saving, undo and Play therefore never see them, and the map file
// holds only the icon. Nothing here changes how a sound plays.
#include "AssetManager.h"
#include "Component/AudioComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Mesh/StaticMesh.h"
#include "ObjectSoundAuthoring.h"
#include "Paths.h"
#include "PrototypeMapComponent.h"
#include "SoundAuthoringSources.h"
#include "World.h"
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <numbers>
#include <rapidjson/document.h>
#include <string>
#include <type_traits>
#include <unordered_map>

class SoundIconMarkerComponent final : public AudioComponent {
public:
  bool showRings = true;
};

class SoundRangeRingComponent;
namespace SoundAuthoring {
inline std::vector<SoundRangeRingComponent *> rings;
}
// One ring per class so an object can carry both (one component per type).
// Not registered: it must never be captured (its mesh has no file).
class SoundRangeRingComponent : public StaticMeshComponent {
public:
  float shownRadius = -1;
  ~SoundRangeRingComponent() override { std::erase(SoundAuthoring::rings, this); }
  void OnRegister() override {
    StaticMeshComponent::OnRegister();
    SoundAuthoring::rings.push_back(this);
  }
};
class SoundHearingRingComponent final : public SoundRangeRingComponent {};
class SoundAudibleRingComponent final : public SoundRangeRingComponent {};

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

// Flat ring in the object's XZ plane, seen from above and below.
inline std::shared_ptr<const StaticMesh> RingMesh(float radius) {
  static std::map<int, std::shared_ptr<const StaticMesh>> cache;
  const int key = static_cast<int>(std::lround(radius));
  if (auto found = cache.find(key); found != cache.end())
    return found->second;
  auto mesh = std::make_shared<StaticMesh>("Sound range ring", "");
  constexpr int Segments = 96;
  const float half = std::clamp(radius * 0.004f, 3.f, 12.f);
  for (int side = 0; side < 2; ++side) {
    const auto base = static_cast<std::uint32_t>(mesh->vertices.size());
    const Vector3 normal{0, side == 0 ? 1.f : -1.f, 0};
    for (int n = 0; n <= Segments; ++n) {
      const float a = 2.f * std::numbers::pi_v<float> * n / Segments;
      const float c = std::cos(a), s = std::sin(a);
      for (float r : {radius - half, radius + half}) {
        MeshVertex v{};
        v.position = {c * r, 0, s * r};
        v.uv = {float(n) / Segments, r < radius ? 0.f : 1.f};
        v.normal = normal;
        v.tangent = {-s, 0, c};
        mesh->vertices.push_back(v);
      }
    }
    for (int n = 0; n < Segments; ++n) {
      const std::uint32_t i0 = base + n * 2, i1 = i0 + 1, i2 = i0 + 2, i3 = i0 + 3;
      if (side == 0)
        mesh->indices.insert(mesh->indices.end(), {i0, i2, i1, i1, i2, i3});
      else
        mesh->indices.insert(mesh->indices.end(), {i0, i1, i2, i1, i3, i2});
    }
  }
  cache[key] = mesh;
  return mesh;
}

template <typename Ring>
void ShowRing(GameObject &object, float radius, const char *materialPath) {
  if (radius <= 0 || object.GetComponent<Ring>())
    return;
  auto *ring = static_cast<Ring *>(object.AddComponent(std::make_unique<Ring>()));
  if (!ring)
    return;
  // Rings are in world centimetres: undo the object's own world scale.
  const float scale = std::abs(object.GetComponent<TransformComponent>()->GetWorldTransform().scale.x);
  const float local = scale > 1e-4f ? radius / scale : radius;
  ring->SetStaticMesh(RingMesh(local));
  ring->shownRadius = radius;
  if (const auto material = AssetManager::Get().LoadMaterial(materialPath))
    ring->SetMaterial(material);
}

// Removes every ring. Call before anything can capture or save a World.
inline void HideRings() {
  const auto now = rings;
  for (auto *ring : now)
    if (auto *object = ring->GetGameObject())
      object->RemoveComponent(ring);
  rings.clear();
}

// Adds missing icons (saved with the map, like the patrol pins) and the rings
// for this frame's drawing. Edit worlds only; call after the editor UI and
// pair with HideRings before the next update. Returns how many icons it added.
inline int RefreshAll() {
  HideRings();
  int added = 0;
  const auto now = sources; // adding components may register more
  for (auto *source : now) {
    auto *object = source->GetGameObject();
    if (!object || object->IsPendingDestroy() || object->GetWorld().HasBegunPlay())
      continue;
    auto *icon = object->GetComponent<SoundIconMarkerComponent>();
    if (!icon) {
      icon = static_cast<SoundIconMarkerComponent *>(object->AddComponent(std::make_unique<SoundIconMarkerComponent>()));
      if (!icon)
        continue;
      ++added;
    }
    if (!icon->showRings)
      continue;
    const Ranges r = RangesOf(*source);
    ShowRing<SoundHearingRingComponent>(*object, r.hearing, "Game/Content/BabyDoll/SoundAuthoring/Hearing.material.json");
    ShowRing<SoundAudibleRingComponent>(*object, r.audible, "Game/Content/BabyDoll/SoundAuthoring/Audible.material.json");
  }
  return added;
}

inline bool Register(ComponentTypeRegistry &r) {
  // The rings are not registered on purpose (see HideRings).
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
