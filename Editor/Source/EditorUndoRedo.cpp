#include "EditorUndoRedo.h"

#include "Core/Log.h"

#include <algorithm>
#include <utility>

void EditorUndoRedo::Register(EditorUndoTarget& target)
{
	if (FindTarget(target) != nullptr) { return; }
	targets.push_back(TargetRecord{ &target });
	ResetHistory(target);
}

void EditorUndoRedo::Unregister(EditorUndoTarget& target)
{
	RemoveEntries(target);
	std::erase_if(targets, [&target](const TargetRecord& record) { return record.target == &target; });
}

void EditorUndoRedo::MarkEdited(EditorUndoTarget& target)
{
	if (TargetRecord* record = FindTarget(target)) { record->editVersion = ++lastIssuedVersion; }
}

void EditorUndoRedo::MarkSaved(EditorUndoTarget& target)
{
	if (TargetRecord* record = FindTarget(target)) { record->savedVersion = record->editVersion; }
}

bool EditorUndoRedo::HasUnsavedChanges(const EditorUndoTarget& target) const
{
	const TargetRecord* record = FindTarget(target);
	return record != nullptr && record->editVersion != record->savedVersion;
}

void EditorUndoRedo::ResetHistory(EditorUndoTarget& target)
{
	TargetRecord* record = FindTarget(target);
	if (record == nullptr) { return; }

	RemoveEntries(target);
	record->recordedVersion = record->editVersion;
	record->failedCaptureVersion.reset();
	record->recordedState = target.CaptureUndoState();
	if (record->recordedState == nullptr)
	{
		// 첫 상태가 없으므로 다음에 성공한 기록이 첫 상태가 되고, 그 전의 편집은 되돌릴 수 없다.
		Log::Write(LogLevel::Warning, "Editor", "Could not capture the initial state for undo");
	}
}

void EditorUndoRedo::RefreshRecordedState(EditorUndoTarget& target)
{
	TargetRecord* record = FindTarget(target);
	// 편집이 남아 있을 때 찍으면 편집 뒤의 상태가 바뀌기 전 상태가 되어 그 편집을 되돌릴 수 없다.
	if (record == nullptr || record->editVersion != record->recordedVersion) { return; }

	// 실패하면 이전 사진을 그대로 쓴다. 잃는 것은 Undo 뒤 선택 같은 편집 아닌 변화뿐이다.
	if (std::shared_ptr<const EditorUndoState> state = target.CaptureUndoState())
	{
		record->recordedState = std::move(state);
	}
}

void EditorUndoRedo::Record()
{
	// 같은 프레임에 여러 문서가 편집되었으면 먼저 편집된 문서부터 쌓아 칸의 순서가 편집 순서와 같게 한다.
	std::vector<TargetRecord*> pending;
	for (TargetRecord& record : targets)
	{
		if (record.editVersion != record.recordedVersion) { pending.push_back(&record); }
	}
	std::sort(pending.begin(), pending.end(), [](const TargetRecord* a, const TargetRecord* b) { return a->editVersion < b->editVersion; });
	for (TargetRecord* record : pending)
	{
		RecordTarget(*record);
	}
}

bool EditorUndoRedo::CanUndo() const
{
	// 기록하지 않은 편집은 Undo가 먼저 기록하거나 그 편집만 되돌리므로 되돌릴 편집으로 센다.
	if (const TargetRecord* unrecorded = FindUnrecordedUndoTarget()) { return unrecorded->target->CanRestoreUndoState(); }
	return appliedCount > 0 && entries[appliedCount - 1].target->CanRestoreUndoState();
}

bool EditorUndoRedo::Undo()
{
	// 기록하지 않은 편집이 있으면 그것까지 쌓아야 "마지막 편집"이 그 편집이 된다.
	Record();

	// 위에서도 담지 못한 편집이 마지막이면, 그 문서를 마지막으로 기록한 상태로 되돌려 그 편집만 되돌린다.
	if (const TargetRecord* found = FindUnrecordedUndoTarget())
	{
		TargetRecord& record = *FindTarget(*found->target);
		if (!record.target->CanRestoreUndoState()) { return false; }
		if (!record.target->RestoreUndoState(*record.recordedState)) { return false; }
		record.editVersion = record.recordedVersion;
		record.failedCaptureVersion.reset();
		return true;
	}

	if (appliedCount == 0) { return false; }
	const Entry& entry = entries[appliedCount - 1];
	TargetRecord* record = FindTarget(*entry.target);
	if (record == nullptr || !entry.target->CanRestoreUndoState()) { return false; }
	if (!entry.target->RestoreUndoState(*entry.before)) { return false; }

	// 되돌린 상태는 이미 기록에 있으므로 기록할 편집이 없는 것으로 맞춘다.
	record->editVersion = entry.beforeVersion;
	record->recordedVersion = entry.beforeVersion;
	record->recordedState = entry.before;
	--appliedCount;
	return true;
}

bool EditorUndoRedo::CanRedo() const
{
	// 기록하지 않은 편집이 있으면 Redo가 그것을 먼저 기록하면서 다시 적용할 칸이 버려진다.
	const bool hasUnrecordedEdit = std::any_of(targets.begin(), targets.end(), [](const TargetRecord& record) { return record.editVersion != record.recordedVersion; });
	if (hasUnrecordedEdit || appliedCount >= entries.size()) { return false; }
	return entries[appliedCount].target->CanRestoreUndoState();
}

bool EditorUndoRedo::Redo()
{
	// Undo 뒤에 새로 편집했다면 여기서 기록되면서 다시 적용할 칸이 버려져, 새 편집이 덮어써지지 않는다.
	Record();

	// 담지 못한 편집이 남아 있으면 다시 적용할 칸이 버려지지 않았다. 그대로 적용하면 그 편집을 덮어쓸 수 있으므로 거절한다.
	const bool hasUnrecordedEdit = std::any_of(targets.begin(), targets.end(), [](const TargetRecord& record) { return record.editVersion != record.recordedVersion; });
	if (hasUnrecordedEdit || appliedCount >= entries.size()) { return false; }

	const Entry& entry = entries[appliedCount];
	TargetRecord* record = FindTarget(*entry.target);
	if (record == nullptr || !entry.target->CanRestoreUndoState()) { return false; }
	if (!entry.target->RestoreUndoState(*entry.after)) { return false; }

	record->editVersion = entry.afterVersion;
	record->recordedVersion = entry.afterVersion;
	record->recordedState = entry.after;
	++appliedCount;
	return true;
}

EditorUndoRedo::TargetRecord* EditorUndoRedo::FindTarget(const EditorUndoTarget& target)
{
	const auto found = std::find_if(targets.begin(), targets.end(), [&target](const TargetRecord& record) { return record.target == &target; });
	return found != targets.end() ? &*found : nullptr;
}

const EditorUndoRedo::TargetRecord* EditorUndoRedo::FindTarget(const EditorUndoTarget& target) const
{
	const auto found = std::find_if(targets.begin(), targets.end(), [&target](const TargetRecord& record) { return record.target == &target; });
	return found != targets.end() ? &*found : nullptr;
}

void EditorUndoRedo::RecordTarget(TargetRecord& record)
{
	if (record.editVersion == record.recordedVersion) { return; }
	// 이 편집은 이미 담지 못했다. 새 편집으로 번호가 바뀔 때까지 다시 시도하지 않는다.
	if (record.failedCaptureVersion == record.editVersion) { return; }

	std::shared_ptr<const EditorUndoState> state = record.target->CaptureUndoState();
	if (state == nullptr)
	{
		// recordedVersion을 맞추지 않아 기록하지 못한 편집이 있음을 남긴다. Redo가 이 편집을 덮어쓰지 않게 하기 위해서다.
		// 실패 이유는 CaptureUndoState가 로그로 남긴다.
		record.failedCaptureVersion = record.editVersion;
		return;
	}

	// Undo로 돌아온 뒤 새로 편집하면 어느 문서의 것이든 뒤쪽 칸으로는 다시 갈 수 없다.
	entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(appliedCount), entries.end());
	// 첫 상태가 없으면 칸을 만들지 않고 이 상태를 첫 상태로 둔다.
	if (record.recordedState != nullptr)
	{
		entries.push_back(Entry{ record.target, record.recordedState, state, record.recordedVersion, record.editVersion });
		if (entries.size() > MaxEntryCount) { entries.erase(entries.begin()); }
	}
	appliedCount = entries.size();

	record.recordedState = std::move(state);
	record.recordedVersion = record.editVersion;
	record.failedCaptureVersion.reset();
}

void EditorUndoRedo::RemoveEntries(const EditorUndoTarget& target)
{
	std::vector<Entry> kept;
	std::size_t keptApplied = 0;
	for (std::size_t index = 0; index < entries.size(); ++index)
	{
		if (entries[index].target == &target) { continue; }
		if (index < appliedCount) { ++keptApplied; }
		kept.push_back(std::move(entries[index]));
	}
	entries = std::move(kept);
	appliedCount = keptApplied;
}

const EditorUndoRedo::TargetRecord* EditorUndoRedo::FindNewestUnrecorded() const
{
	// 첫 상태가 없는 문서는 되돌릴 상태가 없으므로 뺀다.
	const TargetRecord* newest = nullptr;
	for (const TargetRecord& record : targets)
	{
		if (record.editVersion == record.recordedVersion || record.recordedState == nullptr) { continue; }
		if (newest == nullptr || record.editVersion > newest->editVersion) { newest = &record; }
	}
	return newest;
}

const EditorUndoRedo::TargetRecord* EditorUndoRedo::FindUnrecordedUndoTarget() const
{
	const TargetRecord* newest = FindNewestUnrecorded();
	if (newest == nullptr) { return nullptr; }
	// 적용된 마지막 칸보다 나중 편집일 때만 그 편집이 마지막 편집이다.
	if (appliedCount > 0 && entries[appliedCount - 1].afterVersion > newest->editVersion) { return nullptr; }
	return newest;
}
