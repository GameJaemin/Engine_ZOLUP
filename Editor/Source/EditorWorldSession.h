#pragma once

#include "EditorUndoHistory.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

class EditorSelection;
struct ObjectID;
class World;
class WorldContext;

// Paused는 Play World를 유지한 채 Tick만 멈춘 상태다.
enum class EditorPlayState : unsigned char { Editing, Playing, Paused };

class EditorWorldSession
{
public:
	/**
	 * editContext에 빈 World를 넣고 멈춘 칸으로 둔다. 편집 중인 World는 엔진이 갱신하지 않는다.
	 * playContext는 Play 중에만 World를 담는다. 두 칸은 세션보다 오래 살아야 한다.
	 */
	EditorWorldSession(WorldContext& inEditContext, WorldContext& inPlayContext);

	/**
	 * 절대 경로의 맵을 불러오고 선택을 새 World에 연결한 뒤 Edit World를 교체한다.
	 * Play 중이거나 맵 로드나 선택 연결이 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool OpenLevel(const std::filesystem::path& levelPath, EditorSelection& selection);

	/**
	 * Edit World를 연 맵 파일에 저장한다(SaveLevel). Play 중이거나, 연 맵이 없거나(빈 World로 시작), 저장에 실패하면 false를 반환한다.
	 */
	bool SaveLevel();

	/** 마지막으로 연 맵의 절대 경로다. 연 맵이 없으면 비어 있다. */
	const std::filesystem::path& GetLevelPath() const { return openedLevelPath; }

	/**
	 * world가 Edit World면 편집 번호를 올린다. Play World나 이미 교체된 World면 아무 일도 하지 않는다.
	 * 편집이 실제로 적용된 뒤에 호출한다.
	 */
	void NotifyWorldModified(const World& world);

	/** 맵을 열거나 저장한 뒤 Edit World가 편집되었으면 true다. */
	bool HasUnsavedChanges() const { return editVersion != savedVersion; }

	/** 비소유 포인터를 반환한다. 항상 유효하며, 다음 맵 교체 성공 전까지 같은 World를 가리킨다. */
	World* GetEditWorld();
	const World* GetEditWorld() const;

	/**
	 * Edit World의 rootID 객체와 자손으로 저장소 기준 경로 prefabPath(예: Game/Content/Prefabs/Door.prefab.json)에 Prefab 파일을 만들고,
	 * 그 자리를 새 Prefab의 인스턴스로 바꾼 World로 교체한다. 루트는 ID를 유지하고 선택된다.
	 * 맵 파일은 저장하지 않으므로 성공하면 저장하지 않은 변경으로 센다(HasUnsavedChanges).
	 * Play 중이거나, 파일이 이미 있거나, Prefab으로 만들 수 없거나, 복원, 선택 연결 또는 파일 저장에 실패하면
	 * 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool CreatePrefab(const ObjectID& rootID, const std::string& prefabPath, EditorSelection& selection);

	/**
	 * 선택된 객체와 그 자손을 사본으로 보관한다. 앞서 보관한 사본은 버린다. 선택된 조상이 있는 객체는 그 조상과 함께 복사된다.
	 * Play 중이거나, 선택된 객체가 없거나, 다른 Prefab 인스턴스의 안쪽 객체가 선택되었거나, 스냅샷을 담지 못하면
	 * 앞서 보관한 사본을 유지하고 false를 반환한다.
	 */
	bool CopySelectedGameObjects(const EditorSelection& selection);

	/**
	 * 보관한 사본을 Edit World에 새 객체로 만들고 만든 맨 위 객체를 선택한다. 성공하면 편집 번호를 올린다.
	 * 맨 위 객체는 복사할 때의 부모가 있으면 그 자식으로, 없으면 루트로 놓인다(PasteGameObjects).
	 * Play 중이거나, 보관한 사본이 없거나, 만들기에 실패하면 선택을 유지하고 false를 반환한다.
	 */
	bool PasteCopiedGameObjects(EditorSelection& selection);

	/**
	 * 선택된 객체와 그 자손을 Edit World에 새 객체로 만들고 만든 맨 위 객체를 선택한다. 성공하면 편집 번호를 올린다.
	 * 보관한 사본(CopySelectedGameObjects)은 바꾸지 않는다. 놓이는 자리는 PasteCopiedGameObjects와 같다.
	 * 실패 조건은 CopySelectedGameObjects와 같고, 만들기에 실패해도 선택을 유지하고 false를 반환한다.
	 */
	bool DuplicateSelectedGameObjects(EditorSelection& selection);

	/**
	 * 마지막 기록 뒤에 Edit World가 편집되었으면 지금 상태를 Undo 기록에 쌓는다.
	 * 드래그나 글자 입력이 끝난 뒤에 불러야 그 조작 전체가 Undo 한 번이 된다.
	 */
	void RecordUndoState();

	/** 편집 중이고 되돌릴 상태가 있으면 true다. */
	bool CanUndo() const;

	/**
	 * Edit World를 한 칸 앞 상태로 되돌리고 선택을 같은 ObjectID의 객체로 옮긴다. 아직 기록하지 않은 편집은 먼저 기록한 뒤 되돌린다.
	 * 스냅샷을 담지 못해 기록하지 못한 편집이 있으면 그 편집만 되돌리며, 그 편집은 Redo로 다시 적용할 수 없다.
	 * Play 중이거나, 앞 상태가 없거나, 복원 또는 선택 연결에 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool Undo(EditorSelection& selection);

	/** 편집 중이고 Undo로 되돌린 상태가 남아 있으면 true다. Undo 뒤에 새로 편집하면 false가 된다. */
	bool CanRedo() const;

	/**
	 * Undo로 되돌린 Edit World를 한 칸 뒤 상태로 다시 옮기고 선택을 같은 ObjectID의 객체로 옮긴다.
	 * Play 중이거나, 뒤 상태가 없거나, 기록하지 못한 편집이 있거나, 복원 또는 선택 연결에 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool Redo(EditorSelection& selection);

	/**
	 * 저장소 기준 경로 assetPath의 파일을 다시 읽어 Edit World에 반영한다. 그 파일과 거기 기대는 캐시를 버리고(AssetManager::UnloadAssetFile),
	 * Edit World를 저장 형식으로 바꿨다가 다시 읽은 새 World로 교체한다. 선택은 같은 ObjectID로 되살린다.
	 * 옛 에셋 객체를 쥔 Undo 기록과 객체 복사본은 비운다. 저장할 변경이 있는지(HasUnsavedChanges)는 그대로다.
	 * Play 중이거나, World를 저장 형식으로 바꾸지 못하거나, 경로를 해석하지 못하면 아무것도 버리지 않고 false를 반환한다.
	 * 캐시를 버린 뒤 다시 읽기나 선택 연결에 실패하면 기존 Edit World를 그대로 두고 false를 반환한다. 이때 World는 옛 내용으로 남는다.
	 */
	bool ReimportAssetFile(std::string_view assetPath, EditorSelection& selection);

	/**
	 * Edit World의 인스턴스 루트 rootID의 지금 상태로 그 원본 Prefab 파일을 덮어쓰고(ApplyPrefabInstance), 모든 인스턴스를 새 원본으로 다시 펼친 World로 교체한다.
	 * 원본에서 온 객체의 ID가 유지되어 다른 인스턴스와 다른 맵의 Override는 남는다. 선택은 같은 ObjectID로 되살린다.
	 * 옛 원본을 쥔 Undo 기록과 객체 복사본은 비우고, 맵 파일은 저장하지 않으므로 성공하면 저장하지 않은 변경으로 센다.
	 * Play 중이거나, Apply할 수 없거나, 옛 파일을 읽지 못하거나, 파일 저장에 실패하면 파일과 Edit World를 그대로 두고 false를 반환한다.
	 * 파일 저장 뒤 다시 읽기나 선택 연결에 실패하면 옛 파일 내용을 다시 쓰고 Edit World를 그대로 두고 false를 반환한다.
	 * 그 되돌리기 쓰기도 실패하면 파일은 새 내용, Edit World는 옛 내용인 채로 남는다.
	 */
	bool ApplyPrefab(const ObjectID& rootID, EditorSelection& selection);

private:
	// 맵을 열거나 새로 시작한 직후의 Edit World를 Undo 기록의 첫 상태로 둔다.
	void ResetUndoHistory();

	// entry의 상태로 새 World를 만들어 Edit World를 교체하고 편집 번호를 맞춘다.
	// 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	bool RestoreEditWorld(const EditorUndoEntry& entry, EditorSelection& selection);

	// 선택된 객체와 그 자손의 사본을 만든다. 선택된 객체가 없거나, 다른 Prefab 인스턴스의 안쪽 객체가 선택되었거나,
	// 스냅샷을 담지 못하면 nullopt를 반환한다.
	std::optional<GameObjectCopy> MakeCopyOfSelection(const EditorSelection& selection) const;

	// copy를 Edit World에 새 객체로 만들고 만든 맨 위 객체를 선택한 뒤 편집 번호를 올린다.
	// 만들기에 실패하면 선택을 유지하고 false를 반환한다.
	bool PasteCopy(const GameObjectCopy& copy, EditorSelection& selection);

	// Edit World를 담는 엔진의 칸이다. 비소유이며 항상 World가 들어 있다.
	WorldContext& editContext;
	// OpenLevel이 성공하면 채운다. 빈 World로 시작한 세션은 비어 있어 저장할 곳이 없다.
	std::filesystem::path openedLevelPath;
	// Edit World를 편집할 때마다 새 번호를 받는다. 맵을 열거나 새로 시작하면 0이다.
	// Undo가 생기면 저장 시점으로 되돌아왔을 때 savedVersion과 다시 같아질 수 있게 bool 대신 번호로 둔다.
	std::uint64_t editVersion = 0;
	// 지금까지 내준 편집 번호 중 가장 큰 값이다. Undo로 editVersion이 작아져도 줄지 않아, 새 편집이 예전 번호를 다시 받지 않는다.
	std::uint64_t lastIssuedVersion = 0;
	// 마지막으로 맵을 열거나 저장에 성공했을 때의 editVersion이다.
	std::uint64_t savedVersion = 0;
	EditorUndoHistory undoHistory;
	// 마지막으로 Undo 기록에 쌓은 상태의 editVersion이다. editVersion과 다르면 아직 기록하지 않았거나 기록하지 못한 편집이 있다.
	std::uint64_t recordedVersion = 0;
	// 스냅샷을 담지 못한 편집의 editVersion이다. 같은 번호로는 다시 시도하지 않아 실패 로그가 매 프레임 반복되지 않는다.
	// 값이 없으면 실패한 적이 없거나 그 뒤에 기록에 성공했다.
	std::optional<std::uint64_t> failedCaptureVersion;
	// CopySelectedGameObjects가 보관한 사본이다. 맵을 바꿔도 남고, 리임포트하면 비운다. 값이 없으면 복사한 적이 없다.
	std::optional<GameObjectCopy> copiedGameObjects;

	// Play
public:
	/**
	 * Edit World를 복사해 Play World를 만들고 선택을 같은 ObjectID의 객체로 옮긴다.
	 * 편집 중이 아니거나 복사, 복원 또는 선택 연결에 실패하면 Edit 상태를 유지하고 false를 반환한다.
	 */
	bool StartPlay(EditorSelection& selection);

	/** Play World를 버리고 선택을 Edit World의 같은 ObjectID 객체로 되돌린다. 편집 중이면 아무 일도 하지 않는다. */
	void StopPlay(EditorSelection& selection);

	/**
	 * Play 중에만 path(절대 경로)의 맵을 새 Play World로 불러와 지금 Play World를 버리고 바꾼다. 선택은 새 World에서 비운다.
	 * Edit World와 Play 상태(Playing/Paused)는 그대로다. 편집 중이거나 불러오지 못하면 아무것도 바꾸지 않고 false를 반환한다.
	 */
	bool ReplacePlayWorld(const std::filesystem::path& path, EditorSelection& selection);

	/** Playing과 Paused 사이만 바꾸고 Play 칸을 돌리거나 멈춘다. 편집 중이면 false를 반환한다. */
	bool SetPaused(bool paused);

	EditorPlayState GetPlayState() const { return playState; }

	/** 패널, 선택 및 렌더가 쓸 World다. Play 중에는 Play World, 그 밖에는 Edit World이며 비소유다. */
	World* GetActiveWorld();

	/** 패널, 선택 및 렌더가 쓸 칸이다. Play 중에는 Play 칸, 그 밖에는 Edit 칸이다. */
	WorldContext& GetActiveContext();

private:
	// Play World를 담는 엔진의 칸이다. 비소유이며 Play 중에만 World가 들어 있다.
	// 그 World는 Edit World와 ObjectID가 같은 독립 복사본이고 StopPlay에서 파괴한다.
	WorldContext& playContext;
	EditorPlayState playState = EditorPlayState::Editing;
};
