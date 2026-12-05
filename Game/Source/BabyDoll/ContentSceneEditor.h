#pragma once
#include "Audio/SoundID.h"
#include "CharacterContent.h"
#include "ContentSceneState.h"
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
struct ContentSceneEditor : ContentSceneState
{
	ContentSceneEditor();
	~ContentSceneEditor();
	ContentHistory history;
	std::optional<BabyDollCharacters> characterDraft;
	std::array<std::shared_ptr<const Model>, 2> characterModels;
	std::optional<ContentDocument> interactionBefore;
	std::optional<std::vector<ContentItem>> clipboard;
	std::unordered_set<std::string> selection;
	std::string selected;
	std::filesystem::path pendingMap;
	ContextWorld preview;
	std::unordered_map<std::string, ObjectID> proxies;
	EditorCamera camera;
	EditorCameraController controller;
	bool initialized = false, rebuild = false, beginTest = false;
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

std::string ImportBabyDollModel(const std::filesystem::path& root, const std::filesystem::path& source, std::string& error);
