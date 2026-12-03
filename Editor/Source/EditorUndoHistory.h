#pragma once

#include "Scene/SceneSnapshot.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// 편집이 끝난 뒤의 Edit World 상태 하나다.
struct EditorUndoEntry
{
	SceneSnapshot snapshot;
	// 이 상태일 때 EditorWorldSession의 editVersion이다. Undo로 돌아오면 이 번호로 되돌려 저장 여부를 다시 판단한다.
	std::uint64_t editVersion = 0;
};

// Edit World의 상태를 편집 순서대로 담는다. World를 바꾸지 않으며, 담긴 상태를 World에 적용하는 일은 EditorWorldSession이 한다.
class EditorUndoHistory
{
public:
	/** 기록을 모두 버리고 snapshot을 첫 상태로 둔다. 맵을 열거나 새로 시작할 때 부른다. */
	void Reset(SceneSnapshot snapshot, std::uint64_t editVersion);

	/** 지금 상태보다 뒤의 기록(Redo 대상)을 버리고 snapshot을 새 상태로 쌓는다. 기록이 비어 있으면 첫 상태로 둔다. */
	void Record(SceneSnapshot snapshot, std::uint64_t editVersion);

	/** 지금 위치의 상태다. 기록이 비어 있으면 nullptr이다. 반환한 포인터는 다음 Reset, Record 전까지 유효하다. */
	const EditorUndoEntry* GetCurrent() const;

	/** 지금 상태의 한 칸 앞 상태다. 없으면 nullptr이다. 반환한 포인터는 다음 Reset, Record 전까지 유효하다. */
	const EditorUndoEntry* GetPrevious() const;

	/** 지금 위치를 한 칸 앞으로 옮긴다. GetPrevious가 nullptr이면 아무 일도 하지 않는다. */
	void MoveToPrevious();

	/** 지금 상태의 한 칸 뒤 상태다. Undo로 돌아온 적이 없거나 그 뒤에 새로 기록했으면 nullptr이다. 반환한 포인터는 다음 Reset, Record 전까지 유효하다. */
	const EditorUndoEntry* GetNext() const;

	/** 지금 위치를 한 칸 뒤로 옮긴다. GetNext가 nullptr이면 아무 일도 하지 않는다. */
	void MoveToNext();

private:
	// 담아 두는 상태의 최대 개수다. 넘으면 가장 오래된 상태부터 버려, 그보다 앞으로는 되돌릴 수 없다.
	static constexpr std::size_t MaxEntryCount = 100;

	// 오래된 상태부터 담는다. Reset이나 Record를 한 번 부른 뒤에는 항상 하나 이상이다.
	std::vector<EditorUndoEntry> entries;
	// entries 안에서 지금 Edit World와 같은 상태의 위치다. entries가 비어 있으면 의미가 없다.
	std::size_t currentIndex = 0;
};
