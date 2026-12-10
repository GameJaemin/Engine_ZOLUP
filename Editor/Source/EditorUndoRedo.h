#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

/** 문서 하나의 상태 사진이다. 문서마다 상속해 자기 데이터를 담는다. */
class EditorUndoState
{
public:
	virtual ~EditorUndoState() = default;
};

/** 편집 이력에 참여하는 문서다. 상태를 찍고 되돌리는 법을 이력에 알려 준다. */
class EditorUndoTarget
{
public:
	virtual ~EditorUndoTarget() = default;

	/** 지금 상태를 찍는다. 담지 못하면 실패 이유를 로그로 남기고 nullptr을 반환한다. */
	virtual std::shared_ptr<const EditorUndoState> CaptureUndoState() = 0;

	/** 이 문서가 찍은 state로 되돌린다. 실패하면 지금 상태를 그대로 두고 false를 반환한다. */
	virtual bool RestoreUndoState(const EditorUndoState& state) = 0;

	/** 지금 되돌릴 수 있으면 true다. 예를 들어 레벨은 Play 중에 false다. */
	virtual bool CanRestoreUndoState() const = 0;
};

/**
 * 에디터 전체의 편집 이력 하나다. 여러 문서의 편집을 일어난 순서대로 담아, Undo는 어느 문서든 마지막 편집을 되돌린다.
 * 문서마다 편집 번호와 저장 시점을 기억해 저장하지 않은 변경이 있는지도 판단한다.
 */
class EditorUndoRedo
{
public:
	/** target을 등록하고 지금 상태를 첫 상태로 찍는다. target은 Unregister까지 살아 있어야 한다. */
	void Register(EditorUndoTarget& target);

	/** target의 기록을 모두 빼고 등록을 푼다. 등록되지 않았으면 아무 일도 하지 않는다. */
	void Unregister(EditorUndoTarget& target);

	/** target의 편집이 실제로 적용된 뒤에 부른다. 새 편집 번호를 받는다. */
	void MarkEdited(EditorUndoTarget& target);

	/** target의 지금 상태가 파일과 같다고 표시한다. 저장에 성공했거나 파일을 연 뒤에 부른다. */
	void MarkSaved(EditorUndoTarget& target);

	/** 마지막 MarkSaved 뒤에 target이 편집되었으면 true다. Undo로 저장 시점에 돌아오면 다시 false가 된다. */
	bool HasUnsavedChanges(const EditorUndoTarget& target) const;

	/** target의 기록을 모두 빼고 지금 상태를 새 첫 상태로 찍는다. 편집 번호와 저장 시점은 그대로다. */
	void ResetHistory(EditorUndoTarget& target);

	/**
	 * target에 아직 기록하지 않은 편집이 없으면 지금 상태를 다시 찍어 다음 편집의 바뀌기 전 상태로 쓴다.
	 * 편집으로 치지 않는 변화(디자이너의 선택)를 Undo가 되살리게 할 때 부른다. 쌓인 칸은 바꾸지 않는다.
	 */
	void RefreshRecordedState(EditorUndoTarget& target);

	/**
	 * 마지막 기록 뒤에 편집된 문서를 찍어 기록에 쌓는다. 쌓을 때 Undo로 돌아와 있던 뒤쪽 기록은 버린다.
	 * 드래그나 글자 입력이 끝난 프레임에 불러야 그 조작 전체가 Undo 한 번이 된다.
	 */
	void Record();

	/** 되돌릴 편집이 있고 그 문서가 지금 되돌릴 수 있으면 true다. 아직 기록하지 않은 편집도 센다. */
	bool CanUndo() const;

	/**
	 * 어느 문서든 마지막 편집을 되돌린다. 아직 기록하지 않은 편집은 먼저 기록한 뒤 되돌린다.
	 * 상태를 담지 못해 기록하지 못한 편집이 마지막이면 그 편집만 되돌리며, 그 편집은 Redo로 다시 적용할 수 없다.
	 * 되돌릴 편집이 없거나, 그 문서가 지금 되돌릴 수 없거나, 복원에 실패하면 아무것도 바꾸지 않고 false를 반환한다.
	 */
	bool Undo();

	/** Undo로 되돌린 편집이 남아 있고, 기록하지 않은 편집이 없고, 그 문서가 지금 되돌릴 수 있으면 true다. */
	bool CanRedo() const;

	/**
	 * Undo로 되돌린 편집을 다시 적용한다. 아직 기록하지 않은 편집은 먼저 기록하며, 그러면 다시 적용할 편집이 버려진다.
	 * 다시 적용할 편집이 없거나, 기록하지 못한 편집이 남아 있거나, 그 문서가 지금 되돌릴 수 없거나, 복원에 실패하면 false를 반환한다.
	 */
	bool Redo();

private:
	// 담아 두는 칸의 최대 개수다. 넘으면 가장 오래된 칸부터 버려, 그보다 앞으로는 되돌릴 수 없다.
	// 2026-12-10 측정(객체 약 2,000개 맵)에서 레벨 한 칸이 약 10MB였다. 메모리 상한은 필요해질 때 넣는다.
	static constexpr std::size_t MaxEntryCount = 100;

	// 문서 하나의 편집 한 번이다.
	struct Entry
	{
		// 비소유다. Unregister가 그 문서의 칸을 모두 빼므로 칸이 남아 있는 동안 살아 있다.
		EditorUndoTarget* target = nullptr;
		// 편집 전과 후의 상태다. before는 같은 문서의 앞 칸 after와 같은 사진을 함께 가리킨다.
		std::shared_ptr<const EditorUndoState> before;
		std::shared_ptr<const EditorUndoState> after;
		// 각 상태일 때의 편집 번호다. 되돌린 뒤 이 번호로 맞춰 저장 여부를 다시 판단한다.
		std::uint64_t beforeVersion = 0;
		std::uint64_t afterVersion = 0;
	};

	// 등록된 문서 하나의 편집 번호다.
	struct TargetRecord
	{
		// 비소유다. Register부터 Unregister까지 살아 있다.
		EditorUndoTarget* target = nullptr;
		// 지금 상태의 편집 번호다. 편집할 때마다 새 번호를 받고, Undo와 Redo로 돌아간 상태의 번호가 되기도 한다.
		std::uint64_t editVersion = 0;
		// 마지막으로 저장하거나 파일을 열었을 때의 editVersion이다.
		std::uint64_t savedVersion = 0;
		// 마지막으로 기록한 상태의 editVersion이다. editVersion과 다르면 아직 기록하지 않았거나 기록하지 못한 편집이 있다.
		std::uint64_t recordedVersion = 0;
		// 상태를 담지 못한 편집의 editVersion이다. 같은 번호로는 다시 시도하지 않아 실패 로그가 매 프레임 반복되지 않는다.
		std::optional<std::uint64_t> failedCaptureVersion;
		// 마지막으로 기록한 상태다. 다음 칸의 before가 된다. 첫 상태를 담지 못했으면 nullptr이다.
		std::shared_ptr<const EditorUndoState> recordedState;
	};

	TargetRecord* FindTarget(const EditorUndoTarget& target);
	const TargetRecord* FindTarget(const EditorUndoTarget& target) const;
	// record에 기록하지 않은 편집이 있으면 찍어 쌓는다.
	void RecordTarget(TargetRecord& record);
	// target의 칸을 모두 뺀다. 빠진 칸이 적용된 칸이면 appliedCount도 줄인다.
	void RemoveEntries(const EditorUndoTarget& target);
	// 기록하지 못한 편집이 있는 문서 중 가장 나중에 편집된 문서다. 없으면 nullptr이다.
	const TargetRecord* FindNewestUnrecorded() const;
	// 마지막 편집이 아직 기록하지 않았거나 기록하지 못한 편집이면 그 문서를, 기록된 칸이면 nullptr을 준다.
	const TargetRecord* FindUnrecordedUndoTarget() const;

	// 오래된 칸부터 담는다.
	std::vector<Entry> entries;
	// 앞에서부터 적용된 칸의 수다. Undo는 appliedCount - 1번 칸을, Redo는 appliedCount번 칸을 쓴다.
	std::size_t appliedCount = 0;
	// 지금까지 내준 편집 번호 중 가장 큰 값이다. 모든 문서가 함께 써서 번호가 클수록 나중 편집이다.
	std::uint64_t lastIssuedVersion = 0;
	std::vector<TargetRecord> targets;
};
