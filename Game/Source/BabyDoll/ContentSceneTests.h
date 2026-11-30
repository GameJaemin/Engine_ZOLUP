#pragma once
#include "ContentScene.h"
#include "StitchBrainComponent.h"
#include <fstream>
#include <functional>

inline void RunContentSceneTests(const std::filesystem::path& directory, const std::function<void(bool, const char*)>& check)
{
	GameplaySpace stairs;
	stairs.groundPatches = {{{1350, 0, -1000}, {1650, 0, 280}, 0, 640, 32}};
	check(stairs.IsFree({1500, 0, 0}, 30, 120), "player fits below the high part of the staircase");
	check(!stairs.IsFree({1500, 0, -800}, 30, 120), "low stair underside blocks the player rather than clipping through treads");
	check(stairs.IsFree({1500, 0, -600}, 30, 120) && !stairs.IsFree({1500, 0, -600}, 72, 296), "under-stair clearance distinguishes player and monster body heights");
	check(stairs.CanTraverse({1250, 0, 0}, {1750, 0, 0}, 30, 120), "a ground-floor path crosses below the high staircase without moving upstairs");
	const auto underMove = stairs.Move({1250, 0, 0}, {500, 0, 0}, 30, 120);
	check(std::abs(underMove.x - 1750) < 0.1f && underMove.y == 0, "actual movement enters and exits the under-stair space at ground height");
	bool stairWalk = true;
	float stairHeight = 0;
	for (float z = -1020; z <= 280; z += 10)
	{
		const auto ground = stairs.GroundHeight({1500, stairHeight, z}, stairHeight);
		if (!ground)
		{
			stairWalk = false;
			break;
		}
		stairHeight = *ground;
		stairWalk &= stairs.IsFree({1500, stairHeight, z}, 72, 296);
	}
	check(stairWalk && stairHeight == 640, "overhead clearance preserves climbing the full staircase with the monster body");
	stairs.groundPatches.clear();
	check(stairs.IsFree({1500, 0, -800}, 30, 120), "deleting the stair ground patch removes its low-clearance restriction");
	ContentDocument doc;
	ContentItem player;
	player.id = "player";
	player.name = "Player";
	player.kind = ContentKind::PlayerStart;
	player.transform.position = {100, 0, 200};
	doc.items.push_back(player);
	ContentItem monster;
	monster.id = "monster";
	monster.name = "Monster";
	monster.kind = ContentKind::MonsterStart;
	doc.items.push_back(monster);
	ContentItem sound;
	sound.id = "sound";
	sound.kind = ContentKind::Sound;
	sound.asset = "Game/Content/test.wav";
	sound.transform.rotation = Quaternion::CreateFromEulerAngles({15, 30, 45});
	sound.maxDistance = 2000;
	doc.items.push_back(sound);
	std::string error;
	ContentDocument decoded;
	const auto json = EncodeContentDocument(doc);
	check(DecodeContentDocument(json, decoded, error) && EncodeContentDocument(decoded) == json, "content scene round trip preserves transforms, sound ranges and stable IDs");
	ContentHistory history;
	const auto original = doc;
	doc.items[0].transform.position.x += 100;
	history.Commit(original, doc);
	doc.items[0].enabled = false;
	const auto invalid = doc;
	check(ValidateContentDocument(invalid, error), "authoring allows deleting the player start");
	doc.items[0].enabled = true;
	check(history.Undo(doc) && doc.items[0].transform.position.x == 100, "content Undo restores the previous placement");
	check(history.Redo(doc) && doc.items[0].transform.position.x == 200, "content Redo restores the edited placement");
	history.Undo(doc);
	const auto before = doc;
	doc.items[0].transform.position.z += 100;
	history.Commit(before, doc);
	check(!history.Redo(doc), "content new edit discards redo branch");
	const auto intact = EncodeContentDocument(decoded);
	check(!DecodeContentDocument("{\"version\":1}", decoded, error) && EncodeContentDocument(decoded) == intact, "invalid content load preserves the current document");
	auto bad = original;
	bad.items.push_back(bad.items[0]);
	check(!ValidateContentDocument(bad, error), "content scene rejects duplicate IDs");
	bad = original;
	bad.items[0].transform.scale.x = 0;
	check(!ValidateContentDocument(bad, error), "content scene rejects singular transforms");
	bad = original;
	bad.items[2].asset = "../outside.wav";
	check(!ValidateContentDocument(bad, error), "content scene rejects asset paths outside the repository");
	bad = original;
	bad.items[2].maxDistance = bad.items[2].minDistance;
	check(!ValidateContentDocument(bad, error), "content scene rejects inverted sound attenuation ranges");
	std::filesystem::create_directories(directory);
	const auto path = directory / "authoring.scene.json";
	check(SaveContentDocument(path, original, error) && LoadContentDocument(path, decoded, error) && EncodeContentDocument(decoded) == EncodeContentDocument(original), "content scene atomic save and reload preserve the document");
	bad = original;
	bad.items[0].transform.rotation.w = 0;
	check(!SaveContentDocument(path, bad, error) && LoadContentDocument(path, decoded, error) && EncodeContentDocument(decoded) == EncodeContentDocument(original), "invalid scene save preserves the previous file");
	check(ContentFingerprint(original) != ContentFingerprint(doc), "content revisions invalidate stale checkpoint layouts");
	ContentItem wall;
	wall.id = "base:wall";
	wall.name = "Wall";
	wall.source = "Wall#0";
	wall.kind = ContentKind::Existing;
	wall.collision = true;
	wall.transform.position = {100, 50, 200};
	wall.transform.scale = {2, 1, 3};
	const ContentItem clipboard = wall;
	ContentDocument copies = original;
	copies.items.push_back(wall);
	const auto first = MakeContentCopy(clipboard, copies, {100, 0, 0}, error);
	check(first && first->id != wall.id && first->source.empty() && first->templateSource == wall.source && first->transform.position.x == 200 && first->transform.scale.z == 3, "duplicate existing object preserves template, transform and collision with a new ID");
	if (first)
	{
		copies.items.push_back(*first);
		const auto second = MakeContentCopy(clipboard, copies, {200, 0, 0}, error);
		check(second && second->id != first->id && second->transform.position.x == 300, "repeated paste allocates distinct IDs and offsets");
		const auto nested = MakeContentCopy(*first, copies, {100, 0, 0}, error);
		check(nested && nested->templateSource == wall.source && nested->source.empty(), "copy of a copy retains the canonical template rather than the original instance ID");
		wall.transform.position.x = 999;
		check(clipboard.transform.position.x == 100 && first->transform.position.x == 200, "clipboard is a value snapshot independent of later original edits");
		ContentDocument restored;
		check(DecodeContentDocument(EncodeContentDocument(copies), restored, error) && restored.items.back().templateSource == wall.source, "copied base assembly survives scene JSON save and load");
		ContentHistory copyHistory;
		const ContentDocument before = copies;
		copies.items.push_back(*second);
		copyHistory.Commit(before, copies);
		check(copyHistory.Undo(copies) && copies.items.size() == before.items.size() && copyHistory.Redo(copies) && copies.items.back().id == second->id, "paste is one undoable and redoable operation retaining its new ID");
	}
	check(!MakeContentCopy(player, copies, {}, error), "copy cannot create a second singleton player start");
	ContentDocument legacy = original, upgradedDefaults = original;
	ContentItem brassKey;
	brassKey.id = "base:Storage brass key#0";
	brassKey.source = "Storage brass key#0";
	brassKey.name = "Brass key";
	brassKey.kind = ContentKind::Existing;
	ContentItem silverKey = brassKey;
	silverKey.id = "base:Silver key#0";
	silverKey.source = "Silver key#0";
	silverKey.name = "Silver key";
	upgradedDefaults.items.push_back(brassKey);
	upgradedDefaults.items.push_back(silverKey);
	MergeNewContentDefaults(legacy, upgradedDefaults);
	check(legacy.items.size() == original.items.size() + 2 && legacy.items[0].transform.position.x == original.items[0].transform.position.x, "legacy scenes gain both quest keys without changing existing placements");
	legacy.items.back().enabled = false;
	MergeNewContentDefaults(legacy, upgradedDefaults);
	check(legacy.items.size() == original.items.size() + 2 && !legacy.items.back().enabled, "key migration is idempotent and preserves explicitly deleted keys");
	check(IsContentKey(brassKey) && IsContentKey(silverKey) && !MakeContentCopy(brassKey, legacy, {}, error), "quest keys have distinct editor identity and retain their single-pickup gameplay contract");
	GameplaySpace space;
	PrototypeConfig config;
	StitchBrainComponent brain;
	brain.SetPatrolRoute({{200, 0, 0}, {400, 0, 0}, {600, 0, 0}, {800, 0, 0}, {1000, 0, 0}});
	brain.SetStartYaw(35);
	brain.Reset({0, 0, 0});
	check(brain.GetDestination().x == 200 && brain.GetYaw() == 35, "monster uses authored route and start facing");
	brain.SetPatrolRoute({{1300, 640, 700}});
	brain.Reset({0, 0, 0});
	check(brain.GetDestination().y == 640, "authored patrol sequence can target another floor");
	brain.SetPatrolRoute({});
	brain.Reset({300, 0, 400});
	check((brain.GetDestination() - Vector3{300, 0, 400}).Length() < 0.01f, "deleting all patrol points keeps monster at its authored start");
	space.baseGroundEnabled = false;
	check(!space.GroundHeight({0, 0, 0}, 0), "deleted ground-floor group removes character support");
	space.baseGroundEnabled = true;
	space.baseGroundTransform.position.y = 200;
	check(space.GroundHeight({0, 200, 0}, 200) == 200, "moved ground-floor group moves character support");
	space.baseGroundEnabled = false;
	Transform floorCopy;
	floorCopy.position.y = 300;
	space.additionalGroundFloors.push_back(floorCopy);
	check(space.GroundHeight({0, 300, 0}, 300) == 300, "duplicated ground group retains support independently of the original floor");
}
