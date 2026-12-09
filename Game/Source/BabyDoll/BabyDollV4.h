#pragma once
#include "StitchBrainComponent.h"
#include <array>
#include <map>

class GameObject;
class StitchVisualComponent;
class DoorComponent;

// Only a map with rulesVersion=4 owns this state. Values come from PrototypeV4.json.
struct BabyDollV4
{
	float basementDepth = 640;
	float lureRadius = 4500, lureDuration = 10, lureWalkSpeed = 50, lureBreakDistance = 130;
	// v5 5.1.3 (2008): knocks that break a door by kind, knock interval, patrol open time.
	float normalDoorBreakCount = 2, reinforcedDoorBreakCount = 10, doorKnockInterval = 1, doorOpenTimePatrol = 1.5f;
	float assistDeathCount = 5, assistIgnoreCount = 10, assistWrongSoundScale = .25f;
	int assistMode = 1;
	bool assistEnabled = false, assistAuto = true, shutterClosed = false;
	int ignoredMistakes = 0;
	std::array<StitchBrainComponent*, 2> monsters{};
	std::array<Vector3, 2> starts{};
	GameObject* otherVisualRoot = nullptr;
	StitchVisualComponent* otherVisual = nullptr;
	GameObject* shutter = nullptr;
	GameObject* assistVisualRoot = nullptr;
	std::size_t shutterObstacle = 0;
	int activeFloor = 1;
	bool knocking = false;
	std::map<DoorComponent*, float> doorTimers;
	std::map<DoorComponent*, int> doorKnocks;
	bool Load();
};
