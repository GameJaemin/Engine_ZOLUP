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
	Lure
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

const char* ContentKindName(ContentKind kind);
bool IsContentKey(const ContentItem& item);
bool IsContentDoor(const ContentItem& item);
bool IsContentExit(const ContentItem& item);
void MergeNewContentDefaults(ContentDocument& document, const ContentDocument& defaults);
bool ValidateContentDocument(const ContentDocument& document, std::string& error, bool floorMonsters = false);
std::string EncodeContentDocument(const ContentDocument& document);
bool DecodeContentDocument(const std::string& json, ContentDocument& output, std::string& error);
bool SaveContentDocument(const std::filesystem::path& path, const ContentDocument& document, std::string& error);
bool LoadContentDocument(const std::filesystem::path& path, ContentDocument& output, std::string& error);
std::string ContentFingerprint(const ContentDocument& document);
std::optional<ContentItem> MakeContentCopy(const ContentItem& item, const ContentDocument& destination, const Vector3& offset, std::string& error);
bool SaveContentPrefab(const std::filesystem::path& path, const ContentItem& item, std::string& error);
bool LoadContentPrefab(const std::filesystem::path& path, ContentItem& item, std::string& error);
// A drag or text edit is committed once on release/deactivation by the UI.
struct ContentHistory
{
	std::vector<ContentDocument> undo, redo;
	void Commit(const ContentDocument& before, const ContentDocument& after);
	bool Undo(ContentDocument& document);
	bool Redo(ContentDocument& document);
};
