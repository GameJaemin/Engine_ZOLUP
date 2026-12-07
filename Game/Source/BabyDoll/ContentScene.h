#pragma once

#include "Core/Math/Transform.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Authoring data contains no World pointers or transient gameplay state.
enum class ContentKind
{
	Existing,
	Box,
	Model,
	PointLight,
	SpotLight,
	PlayerStart,
	MonsterStart,
	Patrol,
	Checkpoint,
	Sound,
	Obstacle,
	Ground,
	Traversal,
	Exit
};
enum class ContentBehavior
{
	None,
	Hiding,
	Key,
	Door,
	Passage,
	EvacuationMap,
	GlassTile,
	BreakablePot,
	CymbalToy,
	Lure,
	Mechanism
};
struct ContentSoundEvent { const char* kind; const char* event; };
std::optional<ContentSoundEvent> GetContentSoundEvent(ContentBehavior behavior);
struct ContentSoundSettings
{
	std::optional<float> hearingRadius;
	std::string wav;
	float volume = 1.0f;
};
struct ContentItem
{
	std::string id, name, source, asset;
	// Stable design identity and authorable scenario; transforms own trigger volumes.
	std::string designID, role, triggerEvent, triggerTarget, triggerCondition, triggerActions;
	bool triggerOnce = true;
	float mechanismSeconds = 10.0f, mechanismRadius = 1500.0f;
	// Copies refer to the pristine base assembly, independently of the original placement.
	std::string templateSource;
	ContentKind kind = ContentKind::Box;
	ContentBehavior behavior = ContentBehavior::None;
	std::string visualAsset;
	std::string doorOpenWav, doorCloseWav;
	ContentSoundSettings sound;
	Transform visualTransform;
	Vector3 collisionOffset, entryPoint, hidePoint, exitPoint{0, 0, -230}, openOffset{0, 300, 0};
	float interactionRadius = 200, openSeconds = 0.5f, openYaw = 0;
	int keyID = 3, requiredKeyID = 3, hidingUses = 1, passageKind = 0;
	int hidingExitMask = 15;
	bool hidingEntrySideOnly = false;
	bool initiallyLocked = true, breakable = true;
	bool soundPassThrough = false;
	Transform transform;
	Vector3 color{1.0f, 0.93f, 0.82f};
	Vector3 halfExtents{50.0f, 50.0f, 50.0f};
	Vector3 respawnOffset;
	float groundRise = 0.0f;
	float intensity = 1.0f, range = 600.0f, cone = 30.0f;
	float volume = 0.5f, minDistance = 100.0f, maxDistance = 1200.0f;
	float darkRadius = 1500.0f, flickerTime = 0.6f;
	int order = 0;
	bool enabled = true, collision = false, looping = true, proximity = false;
};
struct ContentDocument
{
	std::vector<ContentItem> items;
	bool independent = false;
};

bool IsContentKey(const ContentItem& item);
bool IsContentDoor(const ContentItem& item);
bool IsContentExit(const ContentItem& item);
bool ValidateContentDocument(const ContentDocument& document, std::string& error, bool floorMonsters = false);
std::string EncodeContentDocument(const ContentDocument& document);
std::string ContentFingerprint(const ContentDocument& document);
