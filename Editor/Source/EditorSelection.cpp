#include "EditorSelection.h"

#include "Core/Log.h"
#include "GameObject.h"
#include "World.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <unordered_set>

namespace
{
	// 관찰 중인 World에 등록되어 있고 삭제 예정이 아니면 선택할 수 있다.
	bool CanSelect(const World* world, const GameObject* gameObject)
	{
		if (world == nullptr || !world->ContainsGameObject(gameObject)) { return false; }
		return !gameObject->IsPendingDestroy();
	}
}

EditorSelection::~EditorSelection()
{
	SetWorld(nullptr);
}

bool EditorSelection::SetWorld(World* newWorld)
{
	if (newWorld == observedWorld) { return true; }

	std::uint64_t newSubscriptionId = 0;
	if (newWorld != nullptr)
	{
		newSubscriptionId = newWorld->SubscribeGameObjectDestroying([this](const GameObject& gameObject) noexcept
		{
			// 파괴되는 객체만 목록에서 빼고 나머지 선택은 유지한다.
			if (std::erase(selectedGameObjects, &gameObject) > 0)
			{
				++selectionVersion;
			}
		});

		if (newSubscriptionId == 0) { return false; }
	}

	ClearSelection();
	if (observedWorld != nullptr)
	{
		observedWorld->UnsubscribeGameObjectDestroying(destroyingSubscriptionId);
	}

	observedWorld = newWorld;
	destroyingSubscriptionId = newSubscriptionId;

	return true;
}

bool EditorSelection::Select(GameObject* gameObject)
{
	if (!CanSelect(observedWorld, gameObject)) { return false; }

	// 이미 이 객체 하나만 선택되어 있으면 바뀐 것이 없다.
	if (selectedGameObjects.size() == 1 && selectedGameObjects.front() == gameObject && selectedFolderPaths.empty()) { return true; }

	selectedGameObjects.clear();
	selectedFolderPaths.clear();
	selectedGameObjects.push_back(gameObject);
	++selectionVersion;
	return true;
}

void EditorSelection::SelectFolder(const std::string& folderPath)
{
	// 이미 이 폴더 하나만 선택되어 있으면 바뀐 것이 없다.
	if (selectedGameObjects.empty() && selectedFolderPaths.size() == 1 && selectedFolderPaths.front() == folderPath) { return; }

	selectedGameObjects.clear();
	selectedFolderPaths.clear();
	selectedFolderPaths.push_back(folderPath);
	++selectionVersion;
}

void EditorSelection::ToggleFolderSelection(const std::string& folderPath)
{
	if (std::erase(selectedFolderPaths, folderPath) == 0) { selectedFolderPaths.push_back(folderPath); }
	++selectionVersion;
}

bool EditorSelection::IsFolderSelected(std::string_view folderPath) const
{
	return std::ranges::find(selectedFolderPaths, folderPath) != selectedFolderPaths.end();
}

void EditorSelection::RenameSelectedFolders(std::string_view oldPath, std::string_view newPath)
{
	bool renamedAny = false;
	for (std::string& path : selectedFolderPaths)
	{
		// oldPath 자신이거나 "oldPath/"로 시작하는 아래 폴더만 바꾼다. "Props2"는 "Props" 아래가 아니다.
		const bool isSame = path == oldPath;
		const bool isBelow = path.size() > oldPath.size() && path.starts_with(oldPath) && path[oldPath.size()] == '/';
		if (!isSame && !isBelow) { continue; }

		path = std::string(newPath) + path.substr(oldPath.size());
		renamedAny = true;
	}
	if (renamedAny) { ++selectionVersion; }
}

bool EditorSelection::ToggleSelection(GameObject* gameObject)
{
	// 빼기는 World 확인 없이 한다. 목록에 있는 객체는 파괴 알림으로 이미 걸러져 있다.
	if (std::erase(selectedGameObjects, gameObject) > 0)
	{
		++selectionVersion;
		return true;
	}

	if (!CanSelect(observedWorld, gameObject)) { return false; }

	selectedGameObjects.push_back(gameObject);
	++selectionVersion;
	return true;
}

void EditorSelection::SetSelection(const std::vector<GameObject*>& objects, const std::vector<std::string>& folderPaths)
{
	// 뒤에서부터 넣어 겹친 항목은 뒤쪽 하나만 남긴다. 그래야 마지막에 넣은 객체가 대표 객체로 남는다.
	std::vector<GameObject*> newObjects;
	std::unordered_set<const GameObject*> seenObjects;
	for (auto it = objects.rbegin(); it != objects.rend(); ++it)
	{
		if (CanSelect(observedWorld, *it) && seenObjects.insert(*it).second) { newObjects.push_back(*it); }
	}
	std::ranges::reverse(newObjects);

	std::vector<std::string> newFolderPaths;
	std::unordered_set<std::string_view> seenFolderPaths;
	for (auto it = folderPaths.rbegin(); it != folderPaths.rend(); ++it)
	{
		if (!it->empty() && seenFolderPaths.insert(*it).second) { newFolderPaths.push_back(*it); }
	}
	std::ranges::reverse(newFolderPaths);

	if (newObjects == selectedGameObjects && newFolderPaths == selectedFolderPaths) { return; }

	selectedGameObjects = std::move(newObjects);
	selectedFolderPaths = std::move(newFolderPaths);
	++selectionVersion;
}

void EditorSelection::ClearSelection() noexcept
{
	if (selectedGameObjects.empty() && selectedFolderPaths.empty()) { return; }

	selectedGameObjects.clear();
	selectedFolderPaths.clear();
	++selectionVersion;
}

bool EditorSelection::IsSelected(const GameObject* gameObject) const
{
	return std::ranges::find(selectedGameObjects, gameObject) != selectedGameObjects.end();
}

bool EditorSelection::HasSelectedAncestor(const GameObject& gameObject) const
{
	for (const GameObject* parent = gameObject.GetParent(); parent != nullptr; parent = parent->GetParent())
	{
		if (IsSelected(parent)) { return true; }
	}
	return false;
}

bool DestroySelectedGameObjects(const EditorSelection& selection)
{
	// Destroy는 표시만 하고 선택 목록을 바꾸지 않으므로 목록을 그대로 돌아도 된다.
	bool destroyedAny = false;
	for (GameObject* gameObject : selection.GetSelectedGameObjects())
	{
		if (gameObject->Destroy()) { destroyedAny = true; }
		else { Log::Write(LogLevel::Warning, "Editor", std::format("Could not delete {}", gameObject->GetName())); }
	}
	return destroyedAny;
}
