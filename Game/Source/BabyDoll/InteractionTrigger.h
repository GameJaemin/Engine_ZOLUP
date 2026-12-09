#pragma once

class BoxColliderComponent;
class GameObject;

// The reach of an interactable placement (crawl passage, hiding spot, ...) is an
// engine BoxColliderComponent on the placement object itself (the "· 기능"
// object of the prefab). Its Center/Half Extents are edited in the Inspector
// like any collider; it only overlaps Pawn, so it never blocks anything.
// In Play every trigger starts switched off (no physics body); InteractionOverlaps
// switches on only those near the player, and their overlap events decide.
namespace InteractionTrigger
{
// The trigger on the placement object itself, or nullptr.
BoxColliderComponent* Find(GameObject& placement);
const BoxColliderComponent* Find(const GameObject& placement);
// As authored: Overlap with Pawn and no Block response to any channel.
bool IsSensor(const BoxColliderComponent& collider);
// A trigger in Play: no Block response; Pawn is Overlap (on) or Ignore (off).
bool IsPlayTrigger(const BoxColliderComponent& collider);
// True when the object is an interactable placement (passage, hiding spot, door,
// device ...) carrying an interaction trigger.
bool IsTriggerObject(const GameObject& object);
// Channel WorldDynamic, Overlap with Pawn, Ignore everything else.
void Configure(BoxColliderComponent& collider);
// Play only: Pawn Ignore/Overlap. Off also removes the physics body at once.
void SetOn(BoxColliderComponent& collider, bool on);
}
