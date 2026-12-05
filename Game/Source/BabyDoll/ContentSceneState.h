#pragma once
#include "Audio/SoundID.h"
#include "ContentScene.h"
#include "DoorComponent.h"
#include "GameplaySpace.h"
#include "ObjectID.h"
#include "TraversalComponent.h"
#include <optional>
#include <unordered_map>
#include <unordered_set>

// Placement and gameplay data shared by both launch paths. No editor UI or preview.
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
	ObjectID root;
	DoorComponent *door = nullptr;
	std::size_t obstacle = static_cast<std::size_t>(-1);
	int table = -1;
	bool acquired = false;
	bool destroyed = false;
	bool playerTouching = false;
	float lureRemaining = 0.0f;
	Vector3 lurePosition;
	Vector3 lureDirection;
};
struct ContentSceneState
{
	ContentDocument document, original;
	GameplaySpace originalSpace;
	std::vector<TraversalLink> originalTraversal;
	std::optional<PrototypeConfig> playTuning;
	std::string saved, status;
	std::filesystem::path path;
	std::unordered_map<std::string, ContentBaseBinding> bases;
	std::unordered_map<std::string, std::optional<SoundID>> sounds;
	std::unordered_set<std::string> activatedCheckpoints;
	bool editing = false, testing = false;
	bool absolutePlacements = false;
	std::vector<ContentGameplayBinding> gameplay;
	std::unordered_map<std::string, ObjectID> runtimeRoots;
};
Transform ContentWorldTransform(const ContentSceneState &scene, const ContentItem &item);
bool ContentPlacementEnabled(const ContentSceneState &scene, const ContentItem &item);
