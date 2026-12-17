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
	EvacuationMap, // 저장 번호 유지용. 대피 지도 기능은 지워져 이 값을 만드는 곳이 없다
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
	std::string devTeleportLabel;
	bool triggerOnce = true;
	float mechanismSeconds = 10.0f, mechanismRadius = 1500.0f;
	// Wind-up lure (doll / duck), per placement. -1 = the map GameRules value
	// (lureDuration / lureSpeed x lureDuration / lureRadius / lureSpeed).
	float lureSoundStart = 0.0f, lureSoundEnd = -1.0f, lureTravelDistance = -1.0f, lureNoiseRadius = -1.0f, lureMoveSpeed = -1.0f;
	// Degrees from head-on within which a wall stops the lure instead of sliding along it.
	float lureWallStopAngle = 10.0f;
	// Seconds between the lure's sound plays (its soundWav, else the lure_tick cue).
	float lureSoundInterval = 1.0f;
	// Reusable devices carry their own requirements, outcomes and tuning.
	bool reusableDevice = false;
	std::string activationCondition, completionFlag, successSignal, failureSignal;
	// Door: stays locked until this condition holds, then unlocks once for good.
	std::string unlockCondition;
	// Door: designID of the device (card reader, switch) that opens it. While that
	// device exists, only the device is interactable, never the door itself.
	std::string openedBy;
	int puzzleCount = 5, puzzleMistakes = 3;
	float puzzleMarkerSpeed = .8f, puzzleTrackRadius = .12f, puzzleTrackGain = .8f, puzzleTrackLoss = .45f;
	float puzzleWindow = .08f, puzzleWindowBonus = .14f, puzzleBallX = .33f, puzzleBallY = .21f;
	float alarmSeconds = 4.5f;
	std::string ownerRoom,monitoredShutter;
	float shutterBreakSeconds=0,generatorShutterBreakSeconds=0;
	// Door / shutter: Stitch's knocks that break it (0 = the door kind's GameRules
	// count: normal 2, reinforced/keycard 10) and seconds between knocks
	// (0 = GameRules doorKnockInterval). Used by chase knocks and knock|<id>.
	int breakKnockCount = 0;
	float knockInterval = 0;
	// Belt (beltDown / beltUp): walking into it boards it. Off = [타기] only.
	bool boardOnEnter = true;
	// Story card (role card1 / card2): a card reader that needs it takes it
	// out of the card slot (LV2 true, LV3 false).
	bool consumeOnUse = false;
	// Copies refer to the pristine base assembly, independently of the original placement.
	std::string templateSource;
	ContentKind kind = ContentKind::Box;
	ContentBehavior behavior = ContentBehavior::None;
	std::string visualAsset;
	std::string doorOpenWav, doorCloseWav;
	ContentSoundSettings sound;
	Transform visualTransform;
	Vector3 collisionOffset, entryPoint, hidePoint, exitPoint{0, 0, -230}, openOffset{0, 300, 0};
	// Placement-local interaction volume (cm). Zero half extents use role defaults at the object edge.
	Vector3 interactionBoxCenter, interactionBoxHalf;
	// Passage-local fixed shot; false preserves existing maps' doorway camera.
	bool passageFixedCamera = false;
	Vector3 passageFixedPosition{0,150,-300}, passageFixedTarget{0,60,0};
	float passageFixedFov = 65;
	float interactionRadius = 200, openSeconds = 0.5f, openYaw = 0;
	// Double-door art (bones L_Root / R_Root): when non-zero the door body stays
	// put and each leaf swings this many degrees on its outer hinge, away from
	// the player who opened it. openOffset / openYaw should then be zero.
	float leafOpenYaw = 0;
	int keyID = 3, requiredKeyID = 3, hidingUses = 1, passageKind = 0;
	int hidingExitMask = 15;
	// Entry directions (bits as hidingExitMask, around the entry point).
	int hidingEntryMask = 15;
	// Legacy: true means "entry point side only" (= entry mask 1).
	bool hidingEntrySideOnly = false;
	int EffectiveEntryMask() const { return hidingEntrySideOnly ? 1 : hidingEntryMask; }
	// Hiding camera: behind the player on the entry side, framed from the hips.
	// Heights are above the hiding point (cm); fov in degrees.
	float hidingCameraHeight = 55.0f, hidingAimHeight = 50.0f, hidingCameraDistance = 135.0f, hidingCameraFov = 55.0f;
	bool initiallyLocked = true, breakable = true;
	bool soundPassThrough = false;
	// Room / area: Stitch cannot path or step into this volume (the player still can).
	bool monsterBlocked = false;
	// Door: Stitch can neither open nor break it in any state. Superseded on
	// 2026-12-08 20:08 by doorType "keycard" (passable once unlocked); kept for
	// old maps. He waits in front of it, then returns to patrol.
	bool monsterCannotOpen = false;
	// Door kind (v5 5.1.3): "normal" (breaks on 2nd knock), "reinforced"
	// (10th knock, B1F only) or "keycard" (impassable until the player unlocks
	// it once, then 10th knock). Empty = normal.
	std::string doorType;
	// Pickup / lure: image shown in the bottom-right inventory slot while held (empty = built-in icon).
	std::string inventoryIcon;
	Transform transform;
	Vector3 color{1.0f, 0.93f, 0.82f};
	Vector3 halfExtents{50.0f, 50.0f, 50.0f};
	Vector3 respawnOffset;
	// Checkpoint: respawn facing yaw in degrees (v5 4.14 / 8.7 SpawnFacing). -1 = the object's rotation.
	float spawnFacing = -1.0f;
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
};

bool IsContentKey(const ContentItem& item);
/** 손에 들면 머리 위에 얹는 물건인가: 미끼(오리·라디오)와 B1F 배터리(battery, connector 역할). */
bool CarriedOnHead(const ContentItem& item);
bool IsContentDoor(const ContentItem& item);
bool IsContentExit(const ContentItem& item);
bool ValidateContentDocument(const ContentDocument& document, std::string& error);
std::string EncodeContentDocument(const ContentDocument& document);
std::string ContentFingerprint(const ContentDocument& document);
