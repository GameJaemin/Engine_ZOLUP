#pragma once

class EditorSelection;
class SequencePlayerComponent;
class World;

/**
 * 선택한 객체의 SequencePlayerComponent 슬롯 표를 슬롯 이름, 연결 객체, 트랙 요약으로 보여 주고 연결을 바꾸는 창이다.
 * 연결 값은 컴포넌트의 bindings에만 있고 이 창은 따로 보관하지 않는다.
 */
class SequencePanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * isOpen이 false면 아무것도 하지 않는다. 창의 X 버튼을 누르면 isOpen을 false로 바꾼다.
	 * 슬롯 연결을 바꾸면 그 자리에서 SetBindings로 쓴다.
	 */
	void Draw(EditorSelection& selection, bool& isOpen);

	/** 바로 앞 Draw에서 슬롯 연결을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

public:
	// ImGui 창 이름이다. "창" 메뉴 항목도 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Sequence";

private:
	/** 창 안의 내용을 그린다. Begin과 End 사이에서만 부른다. */
	void DrawContents(EditorSelection& selection);

	/**
	 * 비어 있는 슬롯마다 슬롯 이름과 같은 이름의 객체가 world에 하나뿐이면 연결한다. 이미 연결된 슬롯은 바꾸지 않는다.
	 * 연결한 슬롯 수를 반환하고, 이름이 같은 객체가 여러 개라 건너뛴 슬롯은 로그로 알린다.
	 */
	static int BindSlotsByName(SequencePlayerComponent& player, World& world);

	bool didModifyWorld = false;
};
