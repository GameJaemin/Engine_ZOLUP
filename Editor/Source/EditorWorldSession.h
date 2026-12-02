#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

class EditorSelection;
struct ObjectID;
class World;

// Paused는 Play World를 유지한 채 Tick만 멈춘 상태다.
enum class EditorPlayState : unsigned char { Editing, Playing, Paused };

class EditorWorldSession
{
public:
	EditorWorldSession();
	~EditorWorldSession();

	/** 세션이 닫혀 있으면 빈 Edit World로 세션을 시작한다. 이미 열려 있으면 아무 일도 하지 않는다. */
	void NewLevel();

	/**
	 * 절대 경로의 맵을 불러오고 선택을 새 World에 연결한 뒤 Edit World를 교체한다.
	 * Play 중이거나 맵 로드나 선택 연결이 실패하면 기존 Edit World와 선택을 유지하고 false를 반환한다.
	 */
	bool OpenLevel(const std::filesystem::path& levelPath, EditorSelection& selection);

	/**
	 * Edit World를 연 맵 파일에 저장한다(SaveLevel). Play 중이거나, 연 맵이 없거나(NewLevel로 시작), 저장에 실패하면 false를 반환한다.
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

	/** 렌더 ID 목록을 비우고 Play World와 Edit World를 파괴한다. 닫힌 세션에서는 아무 일도 하지 않는다. */
	void Close() noexcept;

	/** 비소유 포인터를 반환한다. 닫힌 세션에서는 nullptr이며, 다음 맵 교체 성공 또는 Close 전까지 유효하다. */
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

private:
	std::unique_ptr<World> editWorld;
	// OpenLevel이 성공하면 채운다. NewLevel로 시작한 세션은 비어 있어 저장할 곳이 없다.
	std::filesystem::path openedLevelPath;
	// Edit World를 편집할 때마다 1씩 올린다. 맵을 열거나 새로 시작하면 0이다.
	// Undo가 생기면 저장 시점으로 되돌아왔을 때 savedVersion과 다시 같아질 수 있게 bool 대신 번호로 둔다.
	std::uint64_t editVersion = 0;
	// 마지막으로 맵을 열거나 저장에 성공했을 때의 editVersion이다.
	std::uint64_t savedVersion = 0;

	// Play
public:
	/**
	 * Edit World를 복사해 Play World를 만들고 선택을 같은 ObjectID의 객체로 옮긴다.
	 * 편집 중이 아니거나 복사, 복원 또는 선택 연결에 실패하면 Edit 상태를 유지하고 false를 반환한다.
	 */
	bool StartPlay(EditorSelection& selection);

	/** Play World를 버리고 선택을 Edit World의 같은 ObjectID 객체로 되돌린다. 편집 중이면 아무 일도 하지 않는다. */
	void StopPlay(EditorSelection& selection);

	/** Playing과 Paused 사이만 바꾼다. 편집 중이면 false를 반환한다. */
	bool SetPaused(bool paused);

	EditorPlayState GetPlayState() const { return playState; }

	/** 패널, 선택 및 렌더가 쓸 World다. Play 중에는 Play World, 그 밖에는 Edit World이며 비소유다. */
	World* GetActiveWorld();

private:
	// Play 중에만 있다. Edit World와 ObjectID가 같은 독립 복사본이며 StopPlay 또는 Close에서 파괴한다.
	std::unique_ptr<World> playWorld;
	EditorPlayState playState = EditorPlayState::Editing;
};
