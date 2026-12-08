#pragma once
#include "Component/ComponentTypeRegistry.h"
#include "GameObject.h"
#include "ObjectSoundComponent.h"
#include "SoundAuthoringSources.h"
#include <cmath>
#include <string>
#include <vector>

// One sound row of a placed object, authored in the editor. Put it on a child
// object of the prop (one child per row, like trigger steps), so duplicating or
// prefabbing the prop carries its sounds along.
//  - Event rows (Open, Break, Bump...) replace the Config/ObjectSounds.json row
//    of the same event for this one object; other events keep the JSON default.
//  - A Loop row plays its cue continuously at the object while its condition
//    holds (radio, generator hum, room tone): no code per sound source.
class ObjectSoundEventComponent final : public Component {
public:
  int event = 0;
  bool enabled = true;
  std::string sfxID = "door_open";
  std::string wav;       // optional WAV override for the cue
  std::string condition; // Loop only: "flagA,!flagB" (empty = always)
  float volume = 1, radius = 300, minImpactSpeed = 0, duration = 0, cooldown = .5f;
  int reaction = 0, priority = 1;
  bool crossFloor = false, ignoreRadius = false;

  ~ObjectSoundEventComponent() override { SoundAuthoring::RemoveSource(this); }
  void OnRegister() override {
    Component::OnRegister();
    SoundAuthoring::AddSource(this);
  }

  static const std::vector<std::string> &Events() {
    static const std::vector<std::string> n = {"Open", "Close", "Break", "Bump", "Step", "Fall", "Interact", "Loop"};
    return n;
  }
  static const std::vector<std::string> &Reactions() {
    static const std::vector<std::string> n = {"Suspicious", "Chase", "Ignore"};
    return n;
  }
  const std::string &EventName() const { return Events()[event]; }
  bool IsLoop() const { return EventName() == "Loop"; }
  ObjectSoundRule Rule() const {
    ObjectSoundRule r;
    r.event = EventName();
    r.sfxID = sfxID;
    r.radius = radius;
    r.minImpactSpeed = minImpactSpeed;
    r.duration = duration;
    r.cooldown = cooldown;
    r.reaction = reaction == 1 ? StitchState::Chase : StitchState::Suspicious;
    r.ignore = reaction == 2;
    r.crossFloor = crossFloor;
    r.ignoreRadius = ignoreRadius;
    r.priority = priority;
    r.wav = wav;
    r.volume = volume;
    return r;
  }
};

namespace ObjectSoundAuthoring {
// Enabled rows on the direct children of a placed object.
inline std::vector<const ObjectSoundEventComponent *> Rows(const GameObject *root) {
  std::vector<const ObjectSoundEventComponent *> out;
  if (root)
    for (auto *child : root->GetChildren())
      if (auto *row = child->GetComponent<ObjectSoundEventComponent>(); row && row->enabled && !child->IsPendingDestroy())
        out.push_back(row);
  return out;
}

inline bool Register(ComponentTypeRegistry &r) {
  using S = ObjectSoundEventComponent;
  bool ok = r.Register<S, Component>(
      "ObjectSoundEventComponent",
      {.description = "배치 오브젝트의 자식에 부착 · 이 오브젝트의 소리 한 줄 · "
                      "같은 이벤트의 ObjectSounds.json 기본값을 대체 / Loop는 조건 동안 반복 재생"});
  auto choice = [&](const char *name, int S::*member, const std::vector<std::string> &names, const char *label) {
    ok = r.AddField<S>(
             name, [member](const S &s) { return s.*member; },
             [member, &names](S &s, int v) {
               if (v < 0 || v >= int(names.size()))
                 return false;
               s.*member = v;
               return true;
             },
             {.displayName = label, .enumNames = names}) &&
         ok;
  };
  choice("event", &S::event, S::Events(), "이벤트 (Loop = 반복 재생)");
#define SF(name, label)                                                                                                \
  ok = r.AddField<S>(                                                                                                  \
           #name, [](const S &s) { return s.name; }, [](S &s, decltype(S::name) v) { s.name = v; },                     \
           {.displayName = label}) &&                                                                                  \
       ok
  SF(enabled, "사용");
  SF(sfxID, "효과음 ID (Config/AudioCues.json)");
  SF(wav, "WAV 교체 (비우면 효과음 기본)");
  SF(condition, "Loop 재생 조건 (예: radio.static,!radio.broadcast)");
  SF(crossFloor, "다른 층에도 들림");
  SF(ignoreRadius, "반경 무시 (전역 소음)");
  SF(priority, "우선순위");
#undef SF
  choice("reaction", &S::reaction, S::Reactions(), "스티치 반응");
  auto number = [&](const char *name, float S::*member, float hi, const char *label) {
    ok = r.AddField<S>(
             name, [member](const S &s) { return s.*member; },
             [member, hi](S &s, float v) {
               if (!std::isfinite(v) || v < 0 || v > hi)
                 return false;
               s.*member = v;
               return true;
             },
             {.displayName = label, .dragSpeed = .1f}) &&
         ok;
  };
  number("volume", &S::volume, 4, "음량 배율");
  number("radius", &S::radius, 100000, "스티치가 듣는 반경 (cm)");
  number("minImpactSpeed", &S::minImpactSpeed, 100000, "최소 충돌 속도 (Step/Bump/Fall)");
  number("duration", &S::duration, 100, "소음 지속 (초)");
  number("cooldown", &S::cooldown, 100, "재발생 대기 (초)");
  return ok;
}
} // namespace ObjectSoundAuthoring
