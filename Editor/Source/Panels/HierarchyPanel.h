#pragma once

#include "ObjectID.h"

#include <array>
#include <optional>
#include <string>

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
	 */
	void Draw(World& world, EditorSelection& selection);

	/** 남은 Prefab 만들기 요청을 꺼내고 비운다. 없으면 std::nullopt다. */
	std::optional<HierarchyCreatePrefabRequest> TakeCreatePrefabRequest();

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Hierarchy";

private:
	void DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection);

	/** 이름 창을 그린다. 창은 Draw의 창 범위에서 열어야 하므로 목록 순회 뒤에 부른다. */
	void DrawCreatePrefabPopup();

	// 우클릭 메뉴에서 고른 루트다. 창이 열려 있는 동안 유지한다.
	ObjectID createPrefabRootID;
	// 다음 Draw에서 이름 창을 열어야 하면 true다. 메뉴 안에서 바로 열면 창 ID가 그 객체 노드 범위에 묶인다.
	bool openCreatePrefabPopup = false;
	// 널 종료 UTF-8 파일 이름이다. 확장자는 붙이지 않는다.
	std::array<char, 128> prefabNameBuffer{};
	std::optional<HierarchyCreatePrefabRequest> createPrefabRequest;
};
