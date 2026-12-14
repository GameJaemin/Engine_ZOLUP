#pragma once
#include "Component/Component.h"
#include "PrototypeTypes.h"
#include <string_view>

// v5 5.1.3 (2026-12-08 20:08): door kinds decide how Stitch gets through a shut door.
enum class DoorKind
{
	Normal,     // breaks on the NormalDoorBreakCount-th knock (2)
	Reinforced, // breaks on the ReinforcedDoorBreakCount-th knock (10), B1F only
	Keycard     // impassable for Stitch until first unlocked, then like Reinforced
};

inline DoorKind ParseDoorKind(std::string_view text)
{
	if (text == "reinforced") { return DoorKind::Reinforced; }
	if (text == "keycard") { return DoorKind::Keycard; }
	return DoorKind::Normal;
}
inline const char* DoorKindName(DoorKind kind)
{
	return kind == DoorKind::Reinforced ? "reinforced" : kind == DoorKind::Keycard ? "keycard" : "normal";
}

// Field order stays {locked, targetOpen, opening, ...}: older code builds it positionally.
struct DoorState
{
	bool locked = true;
	bool targetOpen = false;
	float opening = 0.0f;
	// Keycard doors: the player has unlocked it at least once (Stitch may then break it).
	bool unlockedOnce = false;
	// Knocks Stitch has landed so far. Kept until the door breaks (damage persists).
	int knocks = 0;
	// A broken door stays open: it cannot be closed, used, or block sound and paths.
	bool broken = false;
};

/** 잠금/개폐/두드림/파괴 상태를 소유한다. 충돌과 메시 반영은 조립 계층의 책임이다. */
class DoorComponent final : public Component
{
public:
	int keyID = 1;
	float useDuration=0.5f;
	Vector3 position;
	DoorKind kind = DoorKind::Normal;
	DoorState state;
	bool Use(int heldItem)
	{
		if (state.broken) { return false; }
		if (state.locked && heldItem != keyID) { return false; }
		if (state.locked) { state.unlockedOnce = true; }
		state.locked = false;
		state.targetOpen = !state.targetOpen;
		duration = useDuration;
		return true;
	}
	// Opens without a key (scripted unlocks such as the stair card). Counts as the first unlock.
	void Unlock(bool open)
	{
		state.locked = false;
		state.unlockedOnce = true;
		if (open) { state.targetOpen = true; state.opening = 1.0f; }
	}
	void OpenForMonster(bool patrol, float patrolSeconds = 1.5f)
	{
		if (state.targetOpen) { return; }
		state.targetOpen = true;
		state.locked = false;
		duration = patrol ? patrolSeconds : 0.2f;
	}
	// Stitch can get through by knocking: a keycard door only once the player unlocked it.
	bool MonsterCanBreak() const { return state.broken || kind != DoorKind::Keycard || state.unlockedOnce; }
	int BreakKnocks(int normalCount, int reinforcedCount) const
	{
		if (breakKnocksOverride > 0) { return breakKnocksOverride; }
		return kind == DoorKind::Normal ? normalCount : reinforcedCount;
	}
	// This door's own knock count and interval from the inspector (0 = GameRules).
	int breakKnocksOverride = 0;
	float knockIntervalOverride = 0.0f;
	// Lands one knock. Returns true when this knock breaks the door.
	bool Knock(int breakKnocks)
	{
		if (state.broken) { return false; }
		++state.knocks;
		if (state.knocks < (breakKnocks < 1 ? 1 : breakKnocks)) { return false; }
		Break();
		return true;
	}
	void Break()
	{
		state.broken = true;
		state.locked = false;
		state.targetOpen = true;
		state.opening = 1.0f;
	}
	void Step(float deltaTime, bool occupied)
	{
		if (state.broken) { state.targetOpen = true; state.opening = 1.0f; return; }
		if (!state.targetOpen && state.opening>0.0f && occupied) { state.targetOpen = true; }
		const float target = state.targetOpen ? 1.0f : 0.0f;
		state.opening += std::clamp(target - state.opening, -deltaTime / duration, deltaTime / duration);
	}
	bool IsPassable() const { return state.broken || state.opening >= 0.999f; }
	void Restore(const DoorState& value) { state = value; duration = useDuration; }
	// Scripted open/close/lock that keeps the kind state (first unlock, knocks, broken).
	// A broken door ignores it: it stays open for good.
	void SetState(bool locked, bool open, float opening)
	{
		if (state.broken) { return; }
		state.locked = locked; state.targetOpen = open; state.opening = opening;
		duration = useDuration;
	}
private:
	float duration = 0.5f;
};
