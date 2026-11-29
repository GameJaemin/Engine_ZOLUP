#pragma once

class EditorSelection;
class GameObject;
class World;

class HierarchyPanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * selection은 전달한 World를 관찰하고 있어야 한다.
	 * 생성 버튼을 누르면 목록 순회 전에 전달받은 World에 루트 객체를 만들고 선택한다.
	 * 객체 목록을 순회하는 동안 목록과 부모 및 자식 관계를 변경하거나 실제 삭제하지 않는다.
	 * 우클릭 메뉴의 Delete는 객체와 자손을 삭제 예정으로만 표시하며, 실제 삭제는 호출자가 Draw 뒤에 World::DestroyPendingGameObjects로 한다.
	 */
	void Draw(World& world, EditorSelection& selection) const;

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Hierarchy";

private:
	void DrawGameObjectNode(GameObject& gameObject, EditorSelection& selection) const;
};
