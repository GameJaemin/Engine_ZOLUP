#include "ContentFieldViews.h"
#include "ContentAuthoring.h"
#include <algorithm>
#include <cctype>
#include <string_view>
#include <vector>

namespace ContentFieldViews
{
namespace
{
using Names = std::vector<std::string_view>;

// Shown on every content component: identity, box, art.
inline const Names &Common() {
  static const Names n = {"designID", "resolvedID", "enabled", "halfExtents", "collisionOffset", "interactionBoxCenter", "interactionBoxHalf",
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
                          "useStructuredSteps", "smashTableObject", "addActionStep"};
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
  // Reach is an engine trigger (BoxColliderComponent beside the component):
  // the game-side interaction box fields are hidden.
  const auto WithTrigger = [](Names own) {
    std::erase_if(own, [](std::string_view f) { return f == "interactionBoxCenter" || f == "interactionBoxHalf"; });
    return own;
  };
  if (type == "DoorContentComponent")
    return join({&Common(), &SoundEvent()},
                {"requiredKeyObject", "requiredKeyID", "initiallyLocked", "unlockCondition", "openedBy", "openOffset",
                 "openSeconds", "openYaw", "leafOpenYaw", "interactionRadius", "doorOpenWav", "doorCloseWav", "breakable",
                 "soundPassThrough", "monsterCannotOpen", "doorType", "breakKnockCount", "knockInterval"});
  if (type == "ShutterContentComponent")
    // breakKnockCount / knockInterval come from DoorContentComponent (the base type).
    return {"ownerRoomObject", "ownerRoom", "shutterBreakSeconds", "generatorShutterBreakSeconds"};
  if (type == "HidingContentComponent")
    return WithTrigger(join({&Common()}, {"fitInteractionTrigger", "entryPoint", "hidePoint", "exitPoint", "hidingUses", "hidingCameraHeight", "hidingAimHeight",
                              "hidingCameraDistance", "hidingCameraFov", "interactionRadius", "breakable",
                              "soundPassThrough"}));
  if (type == "PickupContentComponent")
    return join({&Common(), &SoundEvent()}, {"keyID", "interactionRadius", "inventoryIcon"});
  if (type == "PassageContentComponent") {
    // The reach is the BoxColliderComponent beside it, not the game-side box.
    return WithTrigger(join({&Common()}, {"fitInteractionTrigger", "entryPoint", "exitPoint", "passageKind", "interactionRadius",
                                          "passageFixedCamera", "passageFixedPosition", "passageFixedTarget", "passageFixedFov"}));
  }
  if (type == "LureContentComponent")
    return join({&Common(), &SoundEvent()}, {"interactionRadius", "lureSoundStart", "lureSoundEnd", "lureTravelDistance",
                                             "lureNoiseRadius", "lureMoveSpeed", "lureWallStopAngle", "lureSoundInterval",
                                             "inventoryIcon"});
  if (type == "GeneratorPuzzleComponent" || type == "WiringPuzzleComponent")
    return join({&Common(), &Device()}, {"mechanismSeconds", "mechanismRadius"});
  if (type == "TriggerContentComponent")
    return join({&Common(), &Steps()}, {});
  if (type == "SwitchContentComponent")
    return join({&Common(), &Steps()}, {"interactionRadius"});
  if (type == "ReadableContentComponent")
    return join({&Common(), &Steps()}, {"interactionRadius"});
  if (type == "PlayerStartContentComponent")
    return {"designID", "resolvedID", "enabled", "devTeleportLabel"};
  if (type == "EnemyStartContentComponent")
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
                              "activationCondition", "completionFlag", "successSignal", "boardOnEnter"});
  if (type == "AreaContentComponent")
    return join({&Common()}, {"monsterBlocked"});
  if (type == "MarkerContentComponent")
    return join({&Common()}, {"devTeleportLabel"});
  if (type == "TitleCameraContentComponent")
    return {"designID", "resolvedID", "enabled"};
  if (type == "GroundContentComponent")
    return join({&Common()}, {"groundRise"});
  if (type == "CheckpointContentComponent")
    return join({&Common()}, {"respawnOffset", "spawnFacing", "devTeleportLabel"});
  if (type == "CollisionContentComponent")
    return join({&Common()}, {"soundPassThrough"});
  if (type == "SoundEmitterContentComponent")
    return join({&Common()}, {"asset", "looping", "volume", "minDistance", "maxDistance", "proximity"});
  return {};
}

inline bool Shows(const TypeInfo<Component> &type, std::string_view field) {
  if (type.name == "PrototypePlacementComponent")
    return true; // older maps: every field
  const auto own = Profile(type.name);
  return std::find(own.begin(), own.end(), field) != own.end();
}
// Inspector label of an editable view: the saved field's label.
inline FieldDisplay ViewDisplay(std::string_view field, FieldDisplay display) {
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

template <class T, class Value>
bool ExposeOn(TypeRegistry<Component> &r, std::string_view field, const Detail::Getter<Value> &get, const Detail::Setter<Value> &set,
              const FieldDisplay &display, bool transient) {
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

template <class Value, class... Views>
bool ExposeOnAll(TypeRegistry<Component> &r, std::string_view field, const Detail::Getter<Value> &get, const Detail::Setter<Value> &set,
                 const FieldDisplay &display, bool transient) {
  return (ExposeOn<Views, Value>(r, field, get, set, display, transient) & ...);
}
}

namespace Detail
{
// Registers one placement field: saved and hidden on the base (unless it is an
// editor action), editable on every content component that uses it.
template <class Value>
bool ExposeValue(TypeRegistry<Component> &r, std::string_view field, Getter<Value> get, Setter<Value> set, FieldDisplay display,
            bool transient) {
  bool ok = true;
  if (!transient) {
    auto hidden = display;
    hidden.visibility = FieldVisibility::Hidden;
    ok = r.AddField<PrototypePlacementComponent>(field, get, set, hidden, false);
  }
  return ExposeOnAll<Value, LegacyPlacementComponent, HidingContentComponent, DoorContentComponent,
                     ShutterContentComponent, PickupContentComponent, PassageContentComponent,
                     LureContentComponent, GeneratorPuzzleComponent, WiringPuzzleComponent,
                     TriggerContentComponent, SwitchContentComponent, ReadableContentComponent,
                     PlayerStartContentComponent, EnemyStartContentComponent, PatrolContentComponent,
                     GlassContentComponent, BreakableContentComponent, NoisePropContentComponent,
                     SecurityPanelContentComponent, ConveyorContentComponent, AreaContentComponent,
                     GroundContentComponent, CheckpointContentComponent, CollisionContentComponent,
                     MarkerContentComponent, TitleCameraContentComponent,
                     SoundEmitterContentComponent>(r, field, get, set, display,
                                                                            transient) &&
         ok;
}

using PlacementReference = const PrototypePlacementComponent*;
template bool ExposeValue<bool>(TypeRegistry<Component>&, std::string_view, Getter<bool>, Setter<bool>, FieldDisplay, bool);
template bool ExposeValue<int>(TypeRegistry<Component>&, std::string_view, Getter<int>, Setter<int>, FieldDisplay, bool);
template bool ExposeValue<float>(TypeRegistry<Component>&, std::string_view, Getter<float>, Setter<float>, FieldDisplay, bool);
template bool ExposeValue<std::string>(TypeRegistry<Component>&, std::string_view, Getter<std::string>, Setter<std::string>, FieldDisplay, bool);
template bool ExposeValue<Vector3>(TypeRegistry<Component>&, std::string_view, Getter<Vector3>, Setter<Vector3>, FieldDisplay, bool);
template bool ExposeValue<Transform>(TypeRegistry<Component>&, std::string_view, Getter<Transform>, Setter<Transform>, FieldDisplay, bool);
template bool ExposeValue<PlacementReference>(TypeRegistry<Component>&, std::string_view, Getter<PlacementReference>, Setter<PlacementReference>, FieldDisplay, bool);
}
}
