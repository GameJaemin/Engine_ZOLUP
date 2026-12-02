#pragma once

#include "ObjectID.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class EditorSelection;
class GameObject;
class World;

// Hierarchy의 Create Prefab 창이 남기는 요청이다.
struct HierarchyCreatePrefabRequest
{
	ObjectID rootID;
	// 저장소 기준 경로다. 예: Game/Content/Prefabs/Door.prefab.json
	std::string prefabPath;
};

class HierarchyPanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * selection은 전달한 World를 관찰하고 있어야 한다.
	 * 생성 버튼을 누르면 목록 순회 전에 전달받은 World에 루트 객체를 만들고 선택한다.
	 * 객체 목록을 순회하는 동안 목록과 부모 및 자식 관계를 변경하거나 실제 삭제하지 않는다.
	 * 우클릭 메뉴의 Delete는 객체와 자손을 삭제 예정으로만 표시하며, 실제 삭제는 호출자가 Draw 뒤에 World::DestroyPendingGameObjects로 한다.
	 * 우클릭 메뉴의 Create Prefab...은 이름 창을 열고, Create를 누르면 요청만 남긴다(TakeCreatePrefabRequest).
	 * 노드를 끌어 다른 노드나 목록 아래 빈 곳에 놓으면 요청만 남기고, 목록 순회가 끝난 뒤 이 함수 안에서 부모를 바꾼다.
	 * 선택이 바뀐 뒤 창이 처음 그려질 때 한 번, 선택 객체의 조상 노드를 펼치고 그 줄이 창 밖이면 스크롤한다.
	 * 루트 객체는 폴더 경로별로 묶어 보여 주며 폴더를 객체보다 먼저 그린다. 폴더 줄은 선택할 수 없다.
	 * 객체를 폴더 줄에 놓거나 Move to New Folder..., 폴더의 Rename...을 확인하면 요청만 남기고 목록 순회가 끝난 뒤 폴더 경로를 바꾼다.
	 * 이미 루트인 객체를 목록 아래 빈 곳에 놓으면 폴더에서 뺀다.
	 */
	void Draw(World& world, EditorSelection& selection);

	/** 바로 앞 Draw에서 전달받은 World의 객체를 만들거나, 삭제 예정으로 표시하거나, 풀거나, 부모나 폴더를 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

	/** 남은 Prefab 만들기 요청을 꺼내고 비운다. 없으면 std::nullopt다. */
	std::optional<HierarchyCreatePrefabRequest> TakeCreatePrefabRequest();

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Hierarchy";

private:
	// Draw가 매 프레임 루트 객체의 폴더 경로로 만드는 표시용 나무다. 정의는 cpp에 있다.
	struct FolderNode;

	/** 삭제 예정이 아닌 루트 객체를 폴더 경로별로 모은 나무를 돌려준다. 맨 위 노드는 이름이 없고 폴더 없는 객체를 담는다. */
	static FolderNode BuildFolderTree(World& world);

	/**
	 * folder 안의 하위 폴더(이름순)를 먼저, folder에 바로 들어 있는 객체(등록 순서)를 뒤에 그린다. folder 자신의 줄은 그리지 않는다.
	 * revealFolderPath와 같거나 그 위쪽인 폴더는 펼친다.
	 */
	void DrawFolderNode(const FolderNode& folder, EditorSelection& selection, const std::vector<const GameObject*>& revealPath, const std::string& revealFolderPath);

	/** revealPath가 비어 있지 않으면 맨 앞 객체(선택 객체)의 조상 노드를 펼치고, 선택 객체가 창 밖이면 스크롤한다. */
	void DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection, const std::vector<const GameObject*>& revealPath);

	/** 이름 창을 그린다. 창은 Draw의 창 범위에서 열어야 하므로 목록 순회 뒤에 부른다. */
	void DrawCreatePrefabPopup();

	/**
	 * 순회가 끝난 뒤 남은 부모 바꾸기 요청을 적용한다. 거절되면 이유를 로그로 남긴다.
	 * 지금 부모와 같으면 바꾸지 않되, 루트 객체를 루트로 놓은 경우에는 폴더를 비운다.
	 */
	void ApplyReparentRequest(World& world);

	/** rootFolder에서 정리된 경로 path의 폴더를 찾는다. 빈 경로는 rootFolder 자신이다. 없으면 nullptr다. */
	static const FolderNode* FindFolder(const FolderNode& rootFolder, std::string_view path);

	/** 폴더 이름 창을 그린다. 같은 이름 검사에 이번 프레임의 폴더 나무를 쓴다. 목록 순회 뒤에 부른다. */
	void DrawFolderNamePopup(const FolderNode& rootFolder);

	/** 남은 폴더 옮기기 요청을 적용한다. 자식 객체면 월드 위치를 유지해 루트로 뗀 뒤 넣고, Prefab 인스턴스 안쪽이면 거절하고 로그를 남긴다. */
	void ApplyFolderMoveRequest(World& world);

	/** 남은 폴더 이름 바꾸기 요청을 적용한다. 옛 경로와 같거나 그 아래 폴더에 있는 루트 객체의 경로 앞부분을 새 경로로 바꾼다. */
	void ApplyFolderRenameRequest(World& world);

	// 드래그로 놓은 부모 바꾸기 요청이다. 순회 중에는 관계를 바꿀 수 없어 Draw 끝에서 적용한다.
	struct ReparentRequest
	{
		ObjectID childID;
		// 무효 ID면 부모에서 떼어 루트로 만든다.
		ObjectID newParentID;
	};

	// 객체를 폴더에 넣는 요청이다. 폴더 줄에 놓기와 Move to New Folder...가 함께 쓴다.
	struct FolderMoveRequest
	{
		ObjectID objectID;
		// 정리된 경로다. 빈 문자열이 아니다.
		std::string folderPath;
	};

	// 폴더 이름 바꾸기 요청이다. 두 경로 모두 정리된 경로이며 부모 경로는 같다.
	struct FolderRenameRequest
	{
		std::string oldPath;
		std::string newPath;
	};

	enum class FolderNamePopupMode
	{
		MoveToNewFolder,
		Rename
	};

	// 폴더 이름 창이 무엇을 위해 열렸는지다. 메뉴에서 고를 때 정하고 창이 열려 있는 동안 유지한다.
	struct FolderNamePopup
	{
		FolderNamePopupMode mode = FolderNamePopupMode::MoveToNewFolder;
		// MoveToNewFolder에서 옮길 객체다. Rename에서는 쓰지 않는다.
		ObjectID objectID;
		// 새 폴더가 생길 곳, 또는 이름을 바꿀 폴더의 부모 경로다. 빈 문자열은 맨 위다.
		std::string parentPath;
		// Rename에서 이름을 바꿀 폴더의 경로다.
		std::string oldPath;
	};

	// 우클릭 메뉴에서 고른 루트다. 창이 열려 있는 동안 유지한다.
	ObjectID createPrefabRootID;
	// 다음 Draw에서 이름 창을 열어야 하면 true다. 메뉴 안에서 바로 열면 창 ID가 그 객체 노드 범위에 묶인다.
	bool openCreatePrefabPopup = false;
	// 널 종료 UTF-8 파일 이름이다. 확장자는 붙이지 않는다.
	std::array<char, 128> prefabNameBuffer{};
	std::optional<HierarchyCreatePrefabRequest> createPrefabRequest;

	std::optional<ReparentRequest> reparentRequest;
	std::optional<FolderMoveRequest> folderMoveRequest;
	std::optional<FolderRenameRequest> folderRenameRequest;

	std::optional<FolderNamePopup> folderNamePopup;
	// 다음 Draw에서 폴더 이름 창을 열어야 하면 true다. 이유는 openCreatePrefabPopup과 같다.
	bool openFolderNamePopup = false;
	// 널 종료 UTF-8 폴더 이름 한 칸이다.
	std::array<char, 128> folderNameBuffer{};
	// 다음 Draw에서 펼칠 부모다. 접힌 노드에 놓으면 옮긴 객체가 안 보이므로 펼친다. 무효 ID면 펼칠 노드가 없다.
	ObjectID openParentID;
	// 하이라키에 드러내기를 마지막으로 시도한 EditorSelection 선택 번호다. 다르면 다음에 그려질 때 선택 객체를 드러낸다.
	std::uint64_t revealedSelectionVersion = 0;
	// Draw 시작에서 비우고 편집이 적용되면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
};
