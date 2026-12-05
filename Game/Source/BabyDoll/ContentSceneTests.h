#pragma once
#include "ContentScene.h"
#include "StitchBrainComponent.h"
#include <functional>

inline void RunContentSceneTests(const std::function<void(bool, const char*)>& check)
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
	check(ValidateContentDocument(doc, error), "native placement document accepts valid transforms and sound ranges");
    const auto original = doc;
    auto bad = original;
    bad.items.push_back(bad.items[0]);
    check(!ValidateContentDocument(bad, error), "native placements reject duplicate IDs");
    bad = original;
    bad.items[0].transform.scale.x = 0;
    check(!ValidateContentDocument(bad, error), "native placements reject singular transforms");
    bad = original;
    bad.items[2].asset = "../outside.wav";
    check(!ValidateContentDocument(bad, error), "native placements reject asset paths outside the repository");
    bad = original;
    bad.items[2].maxDistance = bad.items[2].minDistance;
    check(!ValidateContentDocument(bad, error), "native placements reject inverted sound attenuation ranges");
    doc.items[0].transform.position.x += 100;
    check(ContentFingerprint(original) != ContentFingerprint(doc), "native placement revisions invalidate stale checkpoints");
}
