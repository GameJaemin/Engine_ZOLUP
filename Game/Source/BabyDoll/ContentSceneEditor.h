#pragma once
#include "Audio/SoundID.h"
#include "CharacterContent.h"
#include "ContentScene.h"
#include "ContextWorld.h"
#include "DoorComponent.h"
#include "EditorCamera.h"
#include "EditorCameraController.h"
#include "GameplaySpace.h"
#include "TraversalComponent.h"
#include "ObjectID.h"
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>

class World;
class GameObject;
class Model;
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
	DoorComponent* door = nullptr;
	std::size_t obstacle = static_cast<std::size_t>(-1);
	int table = -1;
	bool acquired = false;
	bool playerTouching = false;
	float lureRemaining = 0.0f;
	Vector3 lurePosition;
	Vector3 lureDirection;
};
struct ContentSceneEditor
{
	ContentSceneEditor();
	~ContentSceneEditor();
	ContentDocument document;
	ContentDocument original;
	GameplaySpace originalSpace;
	std::vector<TraversalLink> originalTraversal;
	ContentHistory history;
	std::optional<PrototypeConfig> playTuning;
	std::optional<BabyDollCharacters> characterDraft;
	std::array<std::shared_ptr<const Model>, 2> characterModels;
	std::optional<ContentDocument> interactionBefore;
	std::optional<std::vector<ContentItem>> clipboard;
	std::unordered_set<std::string> selection;
	std::string saved, selected, status;
	std::filesystem::path path;
	std::filesystem::path pendingMap;
	ContextWorld preview;
	std::unordered_map<std::string, ContentBaseBinding> bases;
	std::unordered_map<std::string, ObjectID> proxies;
	std::unordered_map<std::string, std::optional<SoundID>> sounds;
	std::unordered_set<std::string> activatedCheckpoints;
	EditorCamera camera;
	EditorCameraController controller;
	bool initialized = false, editing = false, testing = false, rebuild = false, beginTest = false;
	bool cameraControl = false, showIcons = true, showBounds = true, showDeleted = false, hideRoofs = true, showInfrastructure = true;
	int gizmo = 0;
	int editPoint = 0;
	float snap = 50.0f;
	bool showMoveGrid = true;
	std::string filter, assetPath;
	std::vector<std::string> assets;
	std::vector<std::filesystem::path> pendingModels;
	void* dropWindow = nullptr;
	std::array<long, 4> modelDropArea{};
	void EnableModelDrop();
	void DisableModelDrop() noexcept;
	std::string prefabName = "ReusableObject";
	std::vector<ContentGameplayBinding> gameplay;
	std::unordered_map<std::string, ObjectID> runtimeRoots;
	ContentItem* Selected();
	bool IsSelected(const std::string& id) const;
	void Select(const std::string& id, bool add = false, bool remove = false);
	std::vector<ContentItem> SelectionSnapshot() const;
	void MoveSelection(const Vector3& delta);
	void DeleteSelection();
	bool CopySelection(std::string& error);
	bool PasteSelection(std::string& error);
	bool DuplicateSelection(std::string& error);
};

Transform ContentWorldTransform(const ContentSceneEditor& editor, const ContentItem& item);
bool ContentPlacementEnabled(const ContentSceneEditor& editor, const ContentItem& item);
std::string ImportBabyDollModel(const std::filesystem::path& root, const std::filesystem::path& source, std::string& error);
