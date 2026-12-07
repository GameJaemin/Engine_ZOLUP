#include "EditorUndoHistory.h"

#include <utility>

void EditorUndoHistory::Reset(SceneSnapshot snapshot, std::uint64_t editVersion)
{
	entries.clear();
	entries.push_back({ std::move(snapshot), editVersion });
	currentIndex = 0;
}

void EditorUndoHistory::Record(SceneSnapshot snapshot, std::uint64_t editVersion)
{
	if (entries.empty())
	{
		Reset(std::move(snapshot), editVersion);
		return;
	}

	// Undo로 돌아온 뒤 새로 편집하면 그 뒤의 상태로는 다시 갈 수 없다.
	entries.erase(entries.begin() + currentIndex + 1, entries.end());
	entries.push_back({ std::move(snapshot), editVersion });
	if (entries.size() > MaxEntryCount)
	{
		entries.erase(entries.begin());
	}
	currentIndex = entries.size() - 1;
}

const EditorUndoEntry* EditorUndoHistory::GetCurrent() const
{
	if (entries.empty()) { return nullptr; }
	return &entries[currentIndex];
}

const EditorUndoEntry* EditorUndoHistory::GetPrevious() const
{
	// currentIndex가 0이면 첫 상태라 더 앞이 없다.
	if (entries.empty() || currentIndex == 0) { return nullptr; }
	return &entries[currentIndex - 1];
}

void EditorUndoHistory::MoveToPrevious()
{
	if (GetPrevious() == nullptr) { return; }
	--currentIndex;
}

const EditorUndoEntry* EditorUndoHistory::GetNext() const
{
	// currentIndex가 마지막이면 Undo로 돌아온 상태가 아니라 더 뒤가 없다.
	if (entries.empty() || currentIndex + 1 >= entries.size()) { return nullptr; }
	return &entries[currentIndex + 1];
}

void EditorUndoHistory::MoveToNext()
{
	if (GetNext() == nullptr) { return; }
	++currentIndex;
}
