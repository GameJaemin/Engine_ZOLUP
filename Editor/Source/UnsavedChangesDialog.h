#pragma once

#include <optional>
#include <string>

// 확인 창에서 사용자가 고른 답이다.
enum class UnsavedChangesChoice : unsigned char { Save, DontSave, Cancel };

/** 저장하지 않은 변경이 있을 때 다음 작업 전에 저장 여부를 묻는 모달 창이다. 고른 답만 남기고, 답에 따른 처리는 호출자가 한다. */
class UnsavedChangesDialog
{
public:
	/** 다음 Draw에서 창을 연다. 처리하지 않은 이전 답은 버린다. subject는 "'Lobby' 맵"처럼 창에 보일 대상이고, canSave가 false면 Save 버튼을 막는다. */
	void Open(std::string newSubject, bool newCanSave);

	/** OnGui에서 매 프레임 호출한다. 열려 있으면 창을 그리고, 버튼을 누르면 답을 남기고 닫는다. */
	void Draw();

	/** 남은 답을 꺼내고 비운다. 없으면 std::nullopt다. */
	std::optional<UnsavedChangesChoice> TakeChoice();

private:
	// Open이 받은 값이다. 창이 열려 있는 동안 유지한다.
	std::string subject;
	bool canSave = false;
	// 다음 Draw에서 창을 열어야 하면 true다. OnUpdate에서 바로 열면 창 ID가 그 시점의 ID 범위에 묶인다.
	bool shouldOpen = false;
	std::optional<UnsavedChangesChoice> choice;
};
