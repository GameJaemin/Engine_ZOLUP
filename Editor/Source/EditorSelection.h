#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class GameObject;
class World;

/** 선택과 관찰은 비소유다. 관찰 중인 World를 먼저 파괴하려면 SetWorld(nullptr)로 분리한다. */
class EditorSelection
{
public:
	EditorSelection() = default;
	~EditorSelection();

	EditorSelection(const EditorSelection&) = delete;
	EditorSelection& operator=(const EditorSelection&) = delete;
	EditorSelection(EditorSelection&&) = delete;
	EditorSelection& operator=(EditorSelection&&) = delete;

	/**
	 * World를 바꾸면 기존 선택을 비우고 구독을 해제한다. 같은 World면 기존 선택을 유지한다.
	 * nullptr로 분리할 수 있다. 새 구독이 거절되면 기존 World와 선택을 유지하고 false를 반환한다.
	 */
	bool SetWorld(World* newWorld);

	/** 관찰 중인 World다. 분리했으면 nullptr다. 비소유다. */
	World* GetWorld() const { return observedWorld; }

	/** 선택을 이 객체 하나로 바꾸고 폴더 선택은 비운다. 관찰 중인 World에 미등록이거나 삭제 예정이면 기존 선택을 유지하고 false를 반환한다. */
	bool Select(GameObject* gameObject);

	/** 선택을 이 폴더 하나로 바꾸고 객체 선택은 비운다. folderPath는 정리된 경로다(앞뒤 / 없음, 빈 문자열 아님). */
	void SelectFolder(const std::string& folderPath);

	/** 폴더가 선택에 없으면 넣고, 있으면 뺀다. 객체 선택은 그대로 둔다. */
	void ToggleFolderSelection(const std::string& folderPath);

	bool IsFolderSelected(std::string_view folderPath) const;

	/** 선택한 순서대로 담긴다. 폴더에는 Transform이 없어 기즈모와 Inspector는 쓰지 않는다. 사라진 폴더는 Hierarchy가 그릴 때 뺀다. */
	const std::vector<std::string>& GetSelectedFolderPaths() const { return selectedFolderPaths; }

	/** oldPath와 그 아래 폴더의 선택 경로를 newPath 기준으로 바꾼다. 폴더 이름 바꾸기 뒤에 부른다. 두 경로 모두 정리된 경로다. */
	void RenameSelectedFolders(std::string_view oldPath, std::string_view newPath);
	/** 선택에 없으면 추가해 대표 객체로 만들고, 있으면 뺀다. 추가할 객체가 Select와 같은 이유로 거절되면 false를 반환한다. */
	bool ToggleSelection(GameObject* gameObject);

	/**
	 * 객체와 폴더 선택을 한 번에 바꾼다. objects의 마지막이 대표 객체다.
	 * Select가 거절하는 객체와 겹친 항목(뒤쪽을 남긴다)은 빼며, 결과가 지금과 다를 때만 선택 번호를 올린다.
	 */
	void SetSelection(const std::vector<GameObject*>& objects, const std::vector<std::string>& folderPaths);

	/** 객체와 폴더 선택을 모두 비운다. */
	void ClearSelection() noexcept;

	bool IsSelected(const GameObject* gameObject) const;

	/** gameObject의 부모부터 위로 올라가며 선택된 조상이 있는지 본다. 있으면 그 조상을 따라 움직이고 지워지므로 따로 처리하지 않는다. */
	bool HasSelectedAncestor(const GameObject& gameObject) const;

	/** 선택한 순서대로 담긴다. 같은 객체는 한 번만 있다. */
	const std::vector<GameObject*>& GetSelectedGameObjects() const { return selectedGameObjects; }

	/** 대표 객체(마지막에 선택한 객체)다. 기즈모와 Inspector가 이 객체를 쓴다. 선택이 없으면 nullptr이다. */
	GameObject* GetSelectedGameObject() { return selectedGameObjects.empty() ? nullptr : selectedGameObjects.back(); }
	const GameObject* GetSelectedGameObject() const { return selectedGameObjects.empty() ? nullptr : selectedGameObjects.back(); }

	/** 객체나 폴더 선택 목록, 또는 대표 객체가 실제로 바뀔 때만 1씩 커진다. 같은 선택을 다시 하면 그대로다. 패널은 지난 값과 비교해 선택 변경을 알아낸다. */
	std::uint64_t GetSelectionVersion() const { return selectionVersion; }

private:
	World* observedWorld = nullptr;
	// 마지막 원소가 대표 객체다.
	std::vector<GameObject*> selectedGameObjects;
	// 정리된 폴더 경로다. World 객체가 아니므로 파괴 알림과 상관없다.
	std::vector<std::string> selectedFolderPaths;
	std::uint64_t selectionVersion = 0;
	std::uint64_t destroyingSubscriptionId = 0;
};

/** 선택된 객체를 모두 삭제 예정으로 표시한다(자손 포함). 실제 삭제와 선택에서 빼기는 DestroyPendingGameObjects 때 일어난다. 하나라도 표시했으면 true다. */
bool DestroySelectedGameObjects(const EditorSelection& selection);
