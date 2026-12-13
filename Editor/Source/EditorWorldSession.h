#pragma once

#include "EditorUndoRedo.h"
#include "Scene/SceneSnapshot.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

class EditorSelection;
struct ObjectID;
class World;
class WorldContext;

// Paused는 Play World를 유지한 채 Tick만 멈춘 상태다.
enum class EditorPlayState : unsigned char { Editing, Playing, Paused };

// Edit World를 편집 이력(EditorUndoRedo)에 문서 하나로 등록한다. Undo와 Redo는 이력이 부른다.
class EditorWorldSession : public EditorUndoTarget
{
public:
	/**
	 * editContext에 빈 World를 넣고 멈춘 칸으로 둔 뒤 undoRedo에 등록한다. 편집 중인 World는 엔진이 갱신하지 않는다.
	 * playContext는 Play 중에만 World를 담는다. 두 칸, undoRedo, selection은 세션보다 오래 살아야 한다.
	 * selection은 Undo와 Redo로 World를 바꿀 때 같은 ObjectID로 옮길 선택이다.
	 */
	EditorWorldSession(WorldContext& inEditContext, WorldContext& inPlayContext, EditorUndoRedo& inUndoRedo, EditorSelection& inSelection);

	/** undoRedo에서 등록을 푼다. */
	~EditorWorldSession() override;

	EditorWorldSession(const EditorWorldSession&) = delete;
	EditorWorldSession& operator=(const EditorWorldSession&) = delete;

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

	/** 맵을 열거나 저장한 뒤 Edit World가 편집되었으면 true다. Undo로 그 시점에 돌아오면 다시 false다. */
	bool HasUnsavedChanges() const { return undoRedo.HasUnsavedChanges(*this); }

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

	/** Edit World를 스냅샷으로 찍는다. 담지 못하면 실패 이유를 로그로 남기고 nullptr을 반환한다. */
	std::shared_ptr<const EditorUndoState> CaptureUndoState() override;

	/**
	 * state의 스냅샷으로 새 World를 만들어 Edit World를 교체하고 선택을 같은 ObjectID의 객체로 옮긴다.
	 * 복원 또는 선택 연결에 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool RestoreUndoState(const EditorUndoState& state) override;

	/** Play World는 Edit World의 복사본이라 Play 중에는 Edit World를 되돌리지 않는다. */
	bool CanRestoreUndoState() const override { return playState == EditorPlayState::Editing; }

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
	// 편집 번호, 저장 시점, Undo 기록을 맡는 에디터의 이력이다. 비소유다.
	EditorUndoRedo& undoRedo;
	// Undo와 Redo, 그리고 엔진의 Play World 교체 알림에서 옮길 에디터의 선택이다. 비소유다.
	EditorSelection& undoSelection;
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

	/** Play World의 게임 코드가 World::RequestQuitGame을 불렀으면 true를 반환하고 비운다. 에디터는 이때 Play를 멈춘다. */
	bool TakeQuitGameRequest() { return std::exchange(quitGameRequested, false); }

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
	// 게임 코드의 World::OpenLevel로 엔진이 Play World를 바꿀 때 선택을 따라 옮기는 구독이다. 소멸자에서 해제한다.
	std::uint64_t playReplacingSubscription = 0;
	// 엔진이 Play 칸의 게임 종료 요청을 넘기면 true다. 프로그램 대신 Play만 끝내도록 에디터가 다음 OnUpdate에서 읽는다.
	bool quitGameRequested = false;
};
