#pragma once

#include "ObjectID.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class EditorSelection;
class EditorVisibility;
class GameObject;
class World;
struct ImGuiSelectionRequest;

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
	 * 선택된 객체의 Delete와 선택된 폴더의 Delete Folder는 목록 순회가 끝난 뒤 선택된 객체와 선택된 폴더를 함께 지운다(DeleteSelectedFolders).
	 * 우클릭 메뉴의 Create Prefab...은 저장 폴더 나무와 이름 칸이 있는 창을 열고, Create를 누르면 요청만 남긴다(TakeCreatePrefabRequest).
	 * 인스턴스 루트의 우클릭 메뉴에서 프리팹에 적용을 고르면 요청만 남긴다(TakeApplyPrefabRequest).
	 * 노드를 끌어 다른 노드나 목록 아래 빈 곳에 놓으면 요청만 남기고, 목록 순회가 끝난 뒤 이 함수 안에서 부모를 바꾼다.
	 * 선택된 줄을 끌면 선택된 조상이 없는 선택 객체를 모두 표시 순서로 옮기고, 선택되지 않은 줄을 끌면 그 객체만 옮긴다. 선택된 폴더는 옮기지 않는다.
	 * 여러 개 중 하나라도 옮길 수 없으면 아무것도 옮기지 않는다.
	 * 선택이 바뀐 뒤 창이 처음 그려질 때 한 번, 선택 객체의 조상 노드를 펼치고 그 줄이 창 밖이면 스크롤한다.
	 * 루트 객체는 폴더 경로별로 묶어 보여 주며 폴더를 객체보다 먼저 그린다. World의 폴더 목록에 있는 폴더는 객체가 없어도 보인다.
	 * 폴더 줄을 클릭하면 그 폴더만 선택하고 Ctrl 클릭은 선택에 넣거나 뺀다. 안의 객체는 선택하지 않는다. 펼치기와 접기는 화살표나 더블클릭으로 한다. 목록에 없는 폴더는 선택에서 뺀다.
	 * 화살표 클릭은 선택을 바꾸지 않는다. 이미 선택된 줄은 마우스를 뗄 때 선택을 바꾼다. 우클릭은 선택되지 않은 줄을 그 줄 하나로 선택한 뒤 메뉴를 연다.
	 * 객체를 폴더 줄에 놓거나 Move to New Folder..., 폴더의 Rename...을 확인하면 요청만 남기고 목록 순회가 끝난 뒤 폴더 경로를 바꾼다.
	 * 폴더 줄이나 목록 아래 빈 곳의 New Folder...와 Move to New Folder...로 만든 폴더는 World의 폴더 목록에 더한다. Rename...은 목록의 경로도 바꾼다.
	 * 선택되지 않은 폴더의 Delete Folder는 요청만 남기고, 목록 순회가 끝난 뒤 안의 객체와 하위 폴더를 부모 폴더로 올린 뒤 폴더를 없앤다. 객체는 지우지 않는다.
	 * 이미 루트인 객체를 목록 아래 빈 곳에 놓으면 폴더에서 뺀다.
	 * Shift 클릭은 선택을 마지막으로 Shift 없이 클릭한 줄부터 클릭한 줄까지 보이는 객체 줄과 폴더 줄로 바꾸고, Ctrl+Shift 클릭은 그 줄들을 선택에 더한다.
	 * 시작 줄이 한 번이라도 그려지지 않으면(접힘, 검색, 삭제) 마지막으로 누른 줄(화살표 포함)이 시작 줄이 되고,
	 * 그 줄도 없으면 클릭한 줄만 바꾼다. 클릭한 줄이 객체면 그 객체를 대표 객체로 둔다.
	 * 목록 아래 빈 곳을 보조 키 없이 클릭하거나 목록에 포커스가 있을 때 Esc를 누르면 선택을 모두 푼다.
	 * Ctrl+A는 보이는 객체 줄과 폴더 줄을 모두 선택하며, 대표 객체가 보이면 그대로 둔다.
	 * Hierarchy 창에 포커스가 있는 동안만 ImGui 키보드 이동(io.ConfigFlags의 NavEnableKeyboard)을 켜고, 아니면 끈다. 바뀐 설정은 다음 프레임부터 적용된다.
	 * 화살표 위아래는 옮긴 줄 하나를 선택하고, Shift는 범위를 넓히며, Ctrl은 선택을 두고 옮긴다. Left는 접거나 부모 줄로, Right는 펼친다.
	 * 글자 입력 중이 아니고 모달 창이 없을 때 F2를 누르면 대표 선택 객체의 줄을 이름 입력 칸으로 바꾼다. Enter나 다른 곳 클릭은 확정, Esc는 취소이며, 빈 이름이나 같은 이름이면 바꾸지 않는다.
	 * 목록 맨 왼쪽 눈 칸의 버튼은 그 객체 자신의 에디터 숨김을 바꾼다. World는 바꾸지 않는다. 자신이나 조상이 숨겨진 줄은 이름을 흐리게 그린다.
	 * 검색어가 있으면 이름이나 붙은 컴포넌트의 타입 이름에 검색어를 포함한 객체(대소문자 무시)와 그 조상, 그 객체가 든 폴더만 그리고 걸리지 않은 조상은 흐리게 그린다.
	 */
	void Draw(World& world, EditorSelection& selection, EditorVisibility& visibility);

	/** 바로 앞 Draw에서 전달받은 World의 객체를 만들거나, 삭제 예정으로 표시하거나, 풀거나, 부모나 폴더를 바꿨거나, 폴더 목록이나 객체 이름을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

	/** 남은 Prefab 만들기 요청을 꺼내고 비운다. 없으면 std::nullopt다. */
	std::optional<HierarchyCreatePrefabRequest> TakeCreatePrefabRequest();

	/** 우클릭 메뉴의 프리팹에 적용으로 남은 인스턴스 루트 ID를 꺼내고 비운다. 없으면 std::nullopt다. */
	std::optional<ObjectID> TakeApplyPrefabRequest() { return std::exchange(applyPrefabRequest, std::nullopt); }

	/** Create Prefab 창을 열 때 처음 고를 저장소 기준 폴더다. Game/Content 아래가 아니면 Game/Content/Prefabs를 고른다. */
	void SetDefaultPrefabFolder(std::string_view folder) { defaultPrefabFolder = folder; }

	/**
	 * root로 Prefab을 만드는 창을 다음 Draw에서 연다. folder가 Game/Content 아래가 아니면 Game/Content/Prefabs를 고른다.
	 * root가 인스턴스 루트이거나 인스턴스 안쪽이면 열지 않고 경고 로그를 남긴다.
	 */
	void OpenCreatePrefabPopup(const GameObject& root, std::string_view folder);

	/**
	 * 선택된 폴더를 모두 지우고 선택에서 뺀다. 깊은 폴더부터, 안의 객체와 하위 폴더를 함께 지우지 않는 가장 가까운 상위 폴더로 올린다.
	 * 객체는 지우지 않는다. World를 바꿨으면 true다. Draw의 목록 순회 중에는 부르지 않는다.
	 */
	static bool DeleteSelectedFolders(World& world, EditorSelection& selection);

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Hierarchy";

private:
	// Draw가 매 프레임 루트 객체의 폴더 경로로 만드는 표시용 나무다. 정의는 cpp에 있다.
	struct FolderNode;

	/** World 폴더 목록의 폴더와, 삭제 예정이 아닌 루트 객체를 폴더 경로별로 모은 나무를 돌려준다. 맨 위 노드는 이름이 없고 폴더 없는 객체를 담는다. */
	static FolderNode BuildFolderTree(World& world);

	/** folder를 Hierarchy 표시 순서로 돌며 선택된 조상이 없는 선택 객체의 ID를 outIDs 끝에 더한다. 여러 개 끌기에 싣는 목록이다. */
	static void CollectTopSelectedObjectIDs(const FolderNode& folder, const EditorSelection& selection, std::vector<ObjectID>& outIDs);

	/** 검색어가 있으면 이번 Draw에 쓸 걸린 객체, 보일 객체와 보일 폴더를 모은다. 없으면 모두 비운다. */
	void BuildSearchResult(World& world);

	bool IsSearching() const { return !searchText.empty(); }

	/**
	 * folder 안의 하위 폴더(이름순)를 먼저, folder에 바로 들어 있는 객체(등록 순서)를 뒤에 그린다. folder 자신의 줄은 그리지 않는다.
	 * revealFolderPath와 같거나 그 위쪽인 폴더는 펼친다.
	 */
	void DrawFolderNode(const FolderNode& folder, EditorSelection& selection, EditorVisibility& visibility, const std::vector<const GameObject*>& revealPath, const std::string& revealFolderPath);

	/** revealPath가 비어 있지 않으면 맨 앞 객체(선택 객체)의 조상 노드를 펼치고, 선택 객체가 창 밖이면 스크롤한다. */
	void DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection, EditorVisibility& visibility, const std::vector<const GameObject*>& revealPath);

	/** 이번 Draw의 줄 순서로 ImGui 선택 요청(Begin의 요청 뒤에 End의 요청)을 풀어 선택을 한 번에 바꾼다. EndMultiSelect 뒤에 부른다. */
	void ApplySelectionRequests(std::span<const ImGuiSelectionRequest> requests, EditorSelection& selection);

	/** 줄에 프레임이 바뀌어도 같은 선택 번호를 준다. object가 nullptr이면 folderPath의 폴더 줄이다. 처음 보는 줄이면 새 번호를 만든다. */
	std::int64_t GetRowSelectionKey(const GameObject* object, const std::string& folderPath);

	/** 이름 창을 그린다. 창은 Draw의 창 범위에서 열어야 하므로 목록 순회 뒤에 부른다. */
	void DrawCreatePrefabPopup();

	// Create Prefab 창의 저장 폴더 나무 한 칸이다. path는 저장소 기준 경로이고 children은 이름순이다.
	struct PrefabFolderNode
	{
		std::string name;
		std::string path;
		std::vector<PrefabFolderNode> children;
	};

	/** Game/Content와 그 아래 폴더를 디스크에서 읽어 나무로 돌려준다. 읽지 못한 폴더는 빼고 로그를 남긴다. */
	static PrefabFolderNode BuildPrefabFolderTree();

	/** node.path 폴더의 하위 폴더를 이름순으로 채우고 하위 폴더도 같은 방식으로 채운다. 링크와 junction은 넣지 않는다. */
	static void ReadPrefabFolderChildren(PrefabFolderNode& node);

	/** node와 펼쳐진 하위 폴더를 그리고, 클릭한 폴더를 createPrefabFolder로 고른다. reveal이면 고른 폴더의 위쪽을 펼치고 그 줄로 스크롤한다. */
	void DrawPrefabFolderNode(const PrefabFolderNode& node, bool reveal);

	/**
	 * 순회가 끝난 뒤 남은 부모 바꾸기 요청을 적용한다. 한 객체라도 거절되면 아무것도 옮기지 않고 이유를 로그로 남긴다.
	 * 지금 부모와 같은 객체는 바꾸지 않되, 루트 객체를 루트로 놓은 경우에는 폴더를 비운다.
	 */
	void ApplyReparentRequest(World& world);

	/** rootFolder에서 정리된 경로 path의 폴더를 찾는다. 빈 경로는 rootFolder 자신이다. 없으면 nullptr다. */
	static const FolderNode* FindFolder(const FolderNode& rootFolder, std::string_view path);

	/** 폴더 이름 창을 그린다. 같은 이름 검사에 이번 프레임의 폴더 나무를 쓴다. 목록 순회 뒤에 부른다. */
	void DrawFolderNamePopup(const FolderNode& rootFolder);

	/** 남은 폴더 만들기 요청을 적용한다. World의 폴더 목록에 같은 경로가 없을 때만 더한다. */
	void ApplyFolderCreateRequest(World& world);

	/** 남은 폴더 옮기기 요청을 적용한다. 자식 객체면 월드 위치를 유지해 루트로 뗀 뒤 넣는다. 한 객체라도 Prefab 인스턴스 안쪽이면 아무것도 옮기지 않고 로그를 남긴다. */
	void ApplyFolderMoveRequest(World& world);

	/** 남은 폴더 이름 바꾸기 요청을 적용한다. 옛 경로와 같거나 그 아래 폴더에 있는 루트 객체와 폴더 목록 경로의 앞부분을 새 경로로 바꾼다. */
	void ApplyFolderRenameRequest(World& world);

	/** 남은 폴더 지우기 요청을 적용한다. 폴더 안의 객체와 하위 폴더를 부모 폴더로 올리고, 이름이 같은 폴더는 합친다. */
	void ApplyFolderDeleteRequest(World& world);

	/**
	 * oldPath와 같거나 그 아래 폴더에 있는 루트 객체와 폴더 목록 경로의 앞부분을 newPath로 바꾼다. 바꾼 것이 있으면 true다.
	 * oldPath는 정리된 경로이고 newPath는 빈 문자열(맨 위)일 수 있다. 목록에서 겹치는 경로는 하나만, 빈 경로는 빼고 남긴다.
	 */
	static bool ReplaceFolderPathPrefix(World& world, const std::string& oldPath, const std::string& newPath);

	// 드래그로 놓은 부모 바꾸기 요청이다. 순회 중에는 관계를 바꿀 수 없어 Draw 끝에서 적용한다.
	struct ReparentRequest
	{
		// 옮길 객체다. Hierarchy 표시 순서이며 이 순서로 새 부모의 자식 끝에 붙는다.
		std::vector<ObjectID> childIDs;
		// 무효 ID면 부모에서 떼어 루트로 만든다.
		ObjectID newParentID;
	};

	// 객체를 폴더에 넣는 요청이다. 폴더 줄에 놓기와 Move to New Folder...가 함께 쓴다.
	struct FolderMoveRequest
	{
		std::vector<ObjectID> objectIDs;
		// 정리된 경로다. 빈 문자열이 아니다.
		std::string folderPath;
	};

	// 폴더 이름 바꾸기 요청이다. 두 경로 모두 정리된 경로이며 부모 경로는 같다.
	// 폴더 지우기 요청이다. 두 경로 모두 정리된 경로이며 parentPath는 path의 부모로, 빈 문자열이면 맨 위다.
	struct FolderDeleteRequest
	{
		std::string path;
		std::string parentPath;
	};

	struct FolderRenameRequest
	{
		std::string oldPath;
		std::string newPath;
	};

	enum class FolderNamePopupMode
	{
		MoveToNewFolder,
		// 객체 없이 빈 폴더를 만든다.
		NewFolder,
		Rename
	};

	// 폴더 이름 창이 무엇을 위해 열렸는지다. 메뉴에서 고를 때 정하고 창이 열려 있는 동안 유지한다.
	struct FolderNamePopup
	{
		FolderNamePopupMode mode = FolderNamePopupMode::MoveToNewFolder;
		// MoveToNewFolder에서 옮길 객체다. NewFolder와 Rename에서는 쓰지 않는다.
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
	// 이름 창에서 편집 중인 UTF-8 파일 이름이다. 확장자는 붙이지 않는다.
	std::string prefabNameBuffer;
	std::optional<HierarchyCreatePrefabRequest> createPrefabRequest;
	// 원본에 적용할 인스턴스 루트다. World를 통째로 바꾸므로 호출자가 다음 갱신에서 처리한다.
	std::optional<ObjectID> applyPrefabRequest;
	// 호출자가 알려 준 처음 고를 폴더다. 창을 열 때 createPrefabFolder로 옮긴다.
	std::string defaultPrefabFolder;
	// 창에서 고른 저장소 기준 저장 폴더다. 창이 열려 있는 동안 유지한다.
	std::string createPrefabFolder;
	// 창이 열릴 때 한 번 읽는다. 매 프레임 디스크를 읽지 않기 위해서다.
	PrefabFolderNode prefabFolderTree;

	std::optional<ReparentRequest> reparentRequest;
	std::optional<FolderMoveRequest> folderMoveRequest;
	std::optional<FolderRenameRequest> folderRenameRequest;
	// World의 폴더 목록에 더할 폴더의 정리된 경로다. 빈 문자열이 아니다.
	std::optional<std::string> folderCreateRequest;
	std::optional<FolderDeleteRequest> folderDeleteRequest;
	// 선택된 줄의 Delete 메뉴를 고르면 true다. 폴더 경로는 순회 중에 바꾸지 않으므로 Draw 끝에서 선택 전체를 지우고 비운다.
	bool deleteSelectionRequested = false;

	std::optional<FolderNamePopup> folderNamePopup;
	// 다음 Draw에서 폴더 이름 창을 열어야 하면 true다. 이유는 openCreatePrefabPopup과 같다.
	bool openFolderNamePopup = false;
	// 이름 창에서 편집 중인 UTF-8 폴더 이름 한 칸이다.
	std::string folderNameBuffer;
	// 다음 Draw에서 펼칠 부모다. 접힌 노드에 놓으면 옮긴 객체가 안 보이므로 펼친다. 무효 ID면 펼칠 노드가 없다.
	ObjectID openParentID;
	// 이번 Draw에서 그린 한 줄이다. object가 nullptr이면 폴더 줄이고 folderPath(정리된 경로)가 그 폴더다.
	// object는 그 Draw 동안만 빌려 쓴다.
	struct VisibleRow
	{
		GameObject* object = nullptr;
		std::string folderPath;
		// ImGui에 넘긴 선택 번호다. GetRowSelectionKey로 받는다.
		std::int64_t selectionKey = 0;
	};

	// 이번 Draw에서 그린 객체 줄과 폴더 줄을 화면 순서대로 모은다. 순회 전에 비우며 접힌 노드와 폴더 안의 줄은 들어가지 않는다.
	std::vector<VisibleRow> visibleRows;
	// ImGui는 Shift 범위의 시작 줄을 선택 번호로 프레임을 넘어 기억한다. 줄 위치가 바뀌어도 같은 줄을 가리키도록
	// 객체는 ID(Undo로 World가 바뀌어도 같다), 폴더는 경로마다 번호를 하나 주고 다시 쓰지 않는다.
	std::unordered_map<ObjectID, std::int64_t> objectSelectionKeys;
	std::unordered_map<std::string, std::int64_t> folderSelectionKeys;
	std::int64_t nextSelectionKey = 1;
	// 하이라키에 드러내기를 마지막으로 시도한 EditorSelection 선택 번호다. 다르면 다음에 그려질 때 선택 객체를 드러낸다.
	std::uint64_t revealedSelectionVersion = 0;
	// F2로 이름을 고치는 객체다. 무효 ID면 고치는 중이 아니다. Undo로 World가 바뀌어도 같은 객체를 찾도록 ID로 둔다.
	ObjectID renamingObjectID;
	// 입력 칸의 UTF-8 이름이다. 시작할 때 지금 이름으로 채운다.
	std::string renameBuffer;
	// 다음에 그리는 입력 칸에 키보드 초점을 줘야 하면 true다.
	bool focusRenameInput = false;
	// 이번 Draw에서 고치는 객체의 줄을 그렸으면 true다. 못 그렸으면 순회 뒤에 이름 고치기를 끝낸다.
	bool drewRenameRow = false;
	// 눈 버튼을 그리는 맨 왼쪽 칸의 창 기준 x 위치다. Draw가 목록을 그리기 전에 매 프레임 정한다.
	float visibilityColumnX = 0.0f;
	// 검색 칸의 UTF-8 글자다. 비어 있으면 검색하지 않는다.
	std::string searchText;
	// 검색어가 바뀐 프레임에만 true다. 그 프레임에 보일 줄의 조상을 한 번 펼친다.
	bool expandSearchResults = false;
	// 이름이나 붙은 컴포넌트의 타입 이름이 검색어를 포함한 객체다. 이 Draw 동안만 빌려 쓴다.
	std::unordered_set<const GameObject*> searchMatches;
	// 걸린 객체와 그 조상이다. 검색 중에는 여기 있는 객체만 그린다.
	std::unordered_set<const GameObject*> searchShownObjects;
	// 선택된 객체의 조상이다. 접힌 줄 안에 선택 객체가 있는지 알려 주는 데 쓴다. 이 Draw 동안만 빌려 쓴다.
	std::unordered_set<const GameObject*> selectedAncestors;
	// 지금 그리는 줄을 감싼, 펼쳐진 Prefab 인스턴스 루트마다 안쪽 객체 ID다. 루트를 펼칠 때 넣고 자식을 다 그린 뒤 뺀다.
	// nullopt는 원본을 읽지 못한 루트이며, IsInsidePrefabInstance처럼 그 아래를 모두 안쪽으로 본다.
	std::vector<std::optional<std::unordered_set<ObjectID>>> prefabInnerIDStack;
	// 걸린 객체의 루트 조상이 든 폴더와 그 위쪽 폴더의 정리된 경로다.
	std::unordered_set<std::string> searchShownFolders;
	// Draw 시작에서 비우고 편집이 적용되면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
};
