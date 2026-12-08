#pragma once
#include "ContentAuthoring.h"
#include <algorithm>
#include <cctype>
#include <string_view>
#include <vector>

// Every content component keeps its data in one ContentItem, saved under the
// placement's field names. The Inspector shows a type only what it uses:
//  - the saved fields live on the internal base (ContentPlacementData), hidden;
//  - each content component shows editable, unsaved views of its own fields;
//  - PrototypePlacementComponent (older maps) shows every field.
// Files, prefabs, overrides and Play read the same saved fields as before.

namespace ContentFieldViews {
using Names = std::vector<std::string_view>;

// Shown on every content component: identity, box, art.
inline const Names &Common() {
  static const Names n = {"designID", "resolvedID", "enabled", "halfExtents", "collisionOffset",
                          "collision", "color", "visualAsset", "visualTransform", "replaceArt", "artFromPrefab", "artFromPrefabAll",
                          "fitVisualBounds"};
  return n;
}
inline const Names &SoundEvent() {
  static const Names n = {"soundRadius", "soundWav", "soundVolume"};
  return n;
}
inline const Names &Steps() {
  static const Names n = {"eventType", "triggerTarget", "triggerCondition", "triggerOnce", "triggerActions",
                          "useStructuredSteps", "addActionStep"};
  return n;
}
inline const Names &Device() {
  static const Names n = {"interactionRadius", "activationCondition", "completionFlag", "successSignal",
                          "failureSignal", "puzzleCount", "puzzleMistakes", "puzzleMarkerSpeed",
                          "puzzleTrackRadius", "puzzleTrackGain", "puzzleTrackLoss", "puzzleWindow",
                          "puzzleWindowBonus", "puzzleBallX", "puzzleBallY", "alarmSeconds"};
  return n;
}

// The fields a content component uses, by registered type name. A type whose
// parent is also a content component lists only what it adds.
inline Names Profile(std::string_view type) {
  const auto join = [](std::initializer_list<const Names *> parts, Names own) {
    for (auto *part : parts)
      own.insert(own.end(), part->begin(), part->end());
    return own;
  };
  if (type == "DoorContentComponent")
    return join({&Common(), &SoundEvent()},
                {"requiredKeyObject", "requiredKeyID", "initiallyLocked", "unlockCondition", "openedBy", "openOffset",
                 "openSeconds", "openYaw", "interactionRadius", "doorOpenWav", "doorCloseWav", "breakable",
                 "soundPassThrough"});
  if (type == "ShutterContentComponent")
    return {"ownerRoomObject", "ownerRoom", "shutterBreakSeconds", "generatorShutterBreakSeconds"};
  if (type == "HidingContentComponent")
    return join({&Common()}, {"entryPoint", "hidePoint", "exitPoint", "hidingUses", "hidingCameraHeight", "hidingAimHeight",
                              "hidingCameraDistance", "hidingCameraFov", "interactionRadius", "breakable",
                              "soundPassThrough"});
  if (type == "PickupContentComponent")
    return join({&Common(), &SoundEvent()}, {"keyID", "interactionRadius", "inventoryIcon"});
  if (type == "PassageContentComponent")
    return join({&Common()}, {"entryPoint", "exitPoint", "passageKind", "interactionRadius"});
  if (type == "LureContentComponent")
    return join({&Common(), &SoundEvent()}, {"interactionRadius", "mechanismSeconds", "mechanismRadius", "inventoryIcon"});
  if (type == "GeneratorPuzzleComponent" || type == "WiringPuzzleComponent")
    return join({&Common(), &Device()}, {"mechanismSeconds", "mechanismRadius"});
  if (type == "TriggerContentComponent")
    return join({&Common(), &Steps()}, {});
  if (type == "SwitchContentComponent")
    return join({&Common(), &Steps()}, {"interactionRadius"});
  if (type == "ReadableContentComponent")
    return join({&Common(), &Steps()}, {"interactionRadius"});
  if (type == "PlayerStartContentComponent" || type == "EnemyStartContentComponent")
    return {"designID", "resolvedID", "enabled"};
  if (type == "PatrolContentComponent")
    return {"designID", "resolvedID", "enabled", "order"};
  if (type == "GlassContentComponent" || type == "NoisePropContentComponent")
    return join({&Common(), &SoundEvent()}, {});
  if (type == "BreakableContentComponent")
    return join({&Common(), &SoundEvent()}, {"breakable"});
  if (type == "SecurityPanelContentComponent")
    return join({&Common()}, {"interactionRadius", "monitoredShutterObject", "monitoredShutter"});
  if (type == "ConveyorContentComponent")
    return join({&Common()}, {"entryPoint", "exitPoint", "mechanismSeconds", "interactionRadius",
                              "activationCondition", "completionFlag", "successSignal"});
  if (type == "AreaContentComponent")
    return join({&Common()}, {"monsterBlocked"});
  if (type == "MarkerContentComponent")
    return join({&Common()}, {});
  if (type == "GroundContentComponent")
    return join({&Common()}, {"groundRise"});
  if (type == "CheckpointContentComponent")
    return join({&Common()}, {"respawnOffset"});
  if (type == "CollisionContentComponent")
    return join({&Common()}, {"soundPassThrough"});
  if (type == "SoundEmitterContentComponent")
    return join({&Common()}, {"asset", "looping", "volume", "minDistance", "maxDistance", "proximity"});
  return {};
}

inline bool Shows(const ComponentTypeInfo &type, std::string_view field) {
  if (type.name == "PrototypePlacementComponent")
    return true; // older maps: every field
  const auto own = Profile(type.name);
  return std::find(own.begin(), own.end(), field) != own.end();
}
// Inspector label of an editable view: the saved field's label.
inline ComponentFieldDisplay ViewDisplay(std::string_view field, ComponentFieldDisplay display) {
  if (display.displayName.empty())
    for (char c : field) {
      if (display.displayName.empty())
        c = char(std::toupper(static_cast<unsigned char>(c)));
      else if (std::isupper(static_cast<unsigned char>(c)))
        display.displayName.push_back(' ');
      display.displayName.push_back(c);
    }
  return display;
}

template <class T, class G, class S>
bool ExposeOn(ComponentTypeRegistry &r, std::string_view field, const G &get, const S &set,
              const ComponentFieldDisplay &display, bool transient) {
  const auto *type = r.FindByType(typeid(T));
  if (!type || !Shows(*type, field))
    return true;
  // A view's name must differ from the saved field it edits (same hierarchy).
  const std::string name = transient ? std::string(field) : std::string(field) + "View";
  auto shown = ViewDisplay(field, display);
  // A sign's steps field holds the text the player reads.
  if (type->name == "ReadableContentComponent" && field == "triggerActions")
    shown.displayName = "표지판 문구 (구조화 단계를 끄고 입력)";
  return r.AddField<T>(name, get, set, shown, true);
}
template <class... Views, class G, class S>
bool ExposeOnAll(ComponentTypeRegistry &r, std::string_view field, const G &get, const S &set,
                 const ComponentFieldDisplay &display, bool transient) {
  return (ExposeOn<Views>(r, field, get, set, display, transient) & ...);
}

// Registers one placement field: saved and hidden on the base (unless it is an
// editor action), editable on every content component that uses it.
template <class G, class S>
bool Expose(ComponentTypeRegistry &r, std::string_view field, G get, S set, ComponentFieldDisplay display = {},
            bool transient = false) {
  bool ok = true;
  if (!transient) {
    auto hidden = display;
    hidden.visibility = ComponentFieldVisibility::Hidden;
    ok = r.AddField<PrototypePlacementComponent>(field, get, set, hidden, false);
  }
  return ExposeOnAll<LegacyPlacementComponent, HidingContentComponent, DoorContentComponent,
                     ShutterContentComponent, PickupContentComponent, PassageContentComponent,
                     LureContentComponent, GeneratorPuzzleComponent, WiringPuzzleComponent,
                     TriggerContentComponent, SwitchContentComponent, ReadableContentComponent,
                     PlayerStartContentComponent, EnemyStartContentComponent, PatrolContentComponent,
                     GlassContentComponent, BreakableContentComponent, NoisePropContentComponent,
                     SecurityPanelContentComponent, ConveyorContentComponent, AreaContentComponent,
                     GroundContentComponent, CheckpointContentComponent, CollisionContentComponent,
                     MarkerContentComponent, SoundEmitterContentComponent>(r, field, get, set, display,
                                                                            transient) &&
         ok;
}
} // namespace ContentFieldViews
