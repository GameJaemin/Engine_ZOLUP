#pragma once
#include "Audio/SoundID.h"
#include "ContentScene.h"
#include "DoorComponent.h"
#include "GameplaySpace.h"
#include "SceneryCollision.h"
#include "ObjectID.h"
#include "TraversalComponent.h"
#include <optional>
#include <unordered_map>
#include <unordered_set>

// Native map placements and gameplay state. The stock editor owns the Play World.
struct ContentObstacleBinding
{
	std::size_t index;
	Vector3 minimum, maximum;
	bool groundOnly = false;
	float passHeight = 0;
};
struct ContentBaseBinding
{
	ObjectID object;
	Transform initial;
	std::vector<ContentObstacleBinding> obstacles;
	int table = -1;
	std::string driverSource;
};
struct ContentGameplayBinding
{
	ContentItem item;
	// The placement as built (QA 1F-10): play moves item (dropped keys and ducks,
	// walking lures, checkpoint positions); a reset puts it back from here.
	ContentItem authored;
	ObjectID root;
	DoorComponent *door = nullptr;
	std::size_t obstacle = static_cast<std::size_t>(-1);
	int table = -1;
	bool acquired = false;
	int traversal = -1;
	bool destroyed = false;
	bool playerTouching = false;
	// Picking up: the item travels from where it lay to the hand or head over
	// carryBlend seconds instead of appearing there (presentation only).
	bool carryShown = false;
	float carryBlend = 0.0f;
	Transform carryFrom;
	float lureRemaining = 0.0f;
	Vector3 lurePosition;
	Vector3 lureDirection;
	std::optional<Transform> lureArtRestPose; // presentation only
	// The lure was put down by the player (its forward spot light is on) and not picked up since.
	bool lurePlaced = false;
	// Hiding table smash stage last shown (-1 = not yet: the next one is shown
	// without replaying its clip) and whether art filled that stage.
	int tableStage = -1;
	// Double-door leaves (item.leafOpenYaw): swing side chosen when opening
	// starts (+1/-1 along the art's local z, 0 = closed) and the opening shown.
	float leafSide = 0.0f, leafShown = -1.0f;
	bool tableStageArt = false;
};
struct ContentSceneState
{
	ContentDocument document, original;
	// ContentFingerprint(document)다. PrototypeMapComponent가 document 검사를 통과시킨 뒤 한 번 채운다.
	// document는 그 뒤 바뀌지 않으므로 다시 계산하지 않는다. 저장 파일 이름과 저장 내용의 판 확인에 쓴다.
	std::string contentRevision;
	GameplaySpace originalSpace;
	std::vector<TraversalLink> originalTraversal;
	std::string status;
	std::unordered_map<std::string, ContentBaseBinding> bases;
	std::unordered_map<std::string, std::optional<SoundID>> sounds;
	std::unordered_set<std::string> activatedCheckpoints;
	bool testing = false;
	bool absolutePlacements = false;
	std::vector<ContentGameplayBinding> gameplay;
	std::unordered_map<std::string, ObjectID> runtimeRoots;
	// Placed map objects that Play uses as they are (item id -> object in the
	// editor's Play copy). Runtime code binds to these instead of rebuilding.
	std::unordered_map<std::string, ObjectID> placedRoots;
	// Engine BoxColliders on map art (walls, floors, props) by their Scenery*
	// preset. Appended after every placement obstacle when the space is composed.
	SceneryCollision::Boxes scenery;
};
Transform ContentWorldTransform(const ContentSceneState &scene, const ContentItem &item);
bool ContentPlacementEnabled(const ContentSceneState &scene, const ContentItem &item);
// Shared by Play and game-owned authoring diagnostics; no editor dependency.
void ComposeContentGameplaySpace(const ContentSceneState &scene, GameplaySpace &space);
// Where the player reaches to use an item. A door uses its moving leaf: the
// point of the panel nearest to `from` (at the panel's centre height), so it
// follows the panel as it swings open and the whole door width is usable.
Vector3 ContentInteractionPoint(const ContentGameplayBinding &binding, const Vector3 &from);
// A door whose openedBy device is placed: only that device is interactable.
bool ContentInteractionDelegated(const ContentSceneState &scene, const ContentGameplayBinding &binding);
