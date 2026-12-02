#include "EditorWorldSession.h"

#include "AssetManager.h"
#include "Core/Log.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Scene/LevelLoader.h"
#include "ObjectID.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Scene/SceneSnapshot.h"
#include "World.h"
#include "WorldContext.h"

#include <optional>
#include <string>
#include <utility>

namespace
{
	// 선택이 없으면 무효 ID다.
	ObjectID GetSelectedObjectID(const EditorSelection& selection)
	{
		const GameObject* selected = selection.GetSelectedGameObject();
		return selected != nullptr ? selected->GetObjectID() : ObjectID{};
	}

	// 무효 ID이거나 world에 없으면 선택이 비어 있는 채로 둔다.
	void SelectByObjectID(EditorSelection& selection, World& world, const ObjectID& objectID)
	{
		if (!objectID.IsValid()) { return; }
		if (GameObject* object = world.FindGameObject(objectID)) { selection.Select(object); }
	}
}

EditorWorldSession::EditorWorldSession(WorldContext& inEditContext, WorldContext& inPlayContext)
	: editContext(inEditContext)
	, playContext(inPlayContext)
{
	editContext.SetRunning(false);
	editContext.SetWorld(std::make_unique<World>());
}

bool EditorWorldSession::OpenLevel(const std::filesystem::path& levelPath, EditorSelection& selection)
{
	// Edit World를 바꾸면 Play World와 원본이 어긋나므로 Play 중에는 거절한다.
	if (playState != EditorPlayState::Editing) { return false; }

	std::unique_ptr<World> newWorld = std::make_unique<World>();
	if (!LoadLevel(levelPath, *newWorld).has_value()) { return false; }
	if (!selection.SetWorld(newWorld.get())) { return false; }

	// 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	editContext.SetWorld(std::move(newWorld));
	openedLevelPath = levelPath;
	// 방금 읽은 파일과 Edit World가 같다.
	editVersion = 0;
	savedVersion = 0;

	return true;
}

bool EditorWorldSession::SaveLevel()
{
	// 저장 대상은 Edit World라 Play 중에 저장하면 화면의 Play 상태가 저장된다고 착각할 수 있어 거절한다.
	if (playState != EditorPlayState::Editing || openedLevelPath.empty()) { return false; }

	// 엔진의 자유 함수다. 멤버 함수와 이름이 같아 전역 범위로 부른다.
	if (!::SaveLevel(openedLevelPath, *editContext.GetWorld())) { return false; }

	// 실패하면 파일은 이전 내용 그대로이므로 번호를 맞추지 않아 변경이 남은 것으로 둔다.
	savedVersion = editVersion;
	return true;
}

void EditorWorldSession::NotifyWorldModified(const World& world)
{
	// Play World의 편집은 Stop에서 사라지므로 저장할 변경이 아니다.
	if (&world != editContext.GetWorld()) { return; }

	++editVersion;
}

World* EditorWorldSession::GetEditWorld()
{
	return editContext.GetWorld();
}

const World* EditorWorldSession::GetEditWorld() const
{
	return editContext.GetWorld();
}

bool EditorWorldSession::CreatePrefab(const ObjectID& rootID, const std::string& prefabPath, EditorSelection& selection)
{
	// Play World는 Edit World의 복사본이라, Play 중에 Edit World를 바꾸면 둘이 어긋난다.
	if (playState != EditorPlayState::Editing) { return false; }

	// 같은 이름의 파일을 덮어쓰면 그 Prefab을 쓰는 다른 맵이 조용히 바뀌므로 거절한다.
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(prefabPath, absolutePath))
	{
		Log::Write(LogLevel::Error, "Editor", prefabPath + ": could not resolve the prefab path");
		return false;
	}
	std::error_code existsError;
	if (std::filesystem::exists(absolutePath, existsError) || existsError)
	{
		Log::Write(LogLevel::Warning, "Editor", prefabPath + ": prefab file already exists or could not be checked");
		return false;
	}

	AssetManager& assets = AssetManager::Get();

	// 여기까지는 메모리 안의 사본만 바꾼다. 실패하면 Edit World와 파일은 그대로다. 실패 이유는 각 함수가 로그로 남긴다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return false; }

	const std::optional<PrefabFromSubtree> created = CreatePrefabFromSubtree(*snapshot, rootID, prefabPath, assets);
	if (!created.has_value()) { return false; }
	if (!ReplaceSubtreeWithInstance(*snapshot, rootID, *created, assets)) { return false; }

	// 실패한 새 World는 한 번도 그리지 않았으므로 렌더 자원을 정리할 필요 없이 버린다.
	std::unique_ptr<World> newWorld = std::make_unique<World>();
	if (!RestoreWorld(*snapshot, *newWorld)) { return false; }

	// 파일 저장보다 먼저 옮긴다. 저장 뒤에 실패하면 쓴 파일을 지워야 하지만, 지금 실패하면 선택이 기존 World에 그대로 있다.
	if (!selection.SetWorld(newWorld.get())) { return false; }

	if (!SavePrefabFile(absolutePath, created->prefab, assets))
	{
		if (!selection.SetWorld(editContext.GetWorld()))
		{
			// 파괴할 새 World를 계속 관찰하지 않도록 분리한다. nullptr 분리는 실패하지 않는다.
			selection.SetWorld(nullptr);
		}
		return false;
	}

	// 루트는 ID를 유지하므로 같은 ID로 다시 선택한다. 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	SelectByObjectID(selection, *newWorld, rootID);
	editContext.SetWorld(std::move(newWorld));
	// 맵의 객체가 인스턴스로 바뀌었지만 맵 파일은 저장하지 않았으므로 저장할 변경이다.
	++editVersion;
	return true;
}

bool EditorWorldSession::StartPlay(EditorSelection& selection)
{
	if (playState != EditorPlayState::Editing) { return false; }

	// Capture는 실패 이유를 로그로 남기며 Edit World를 바꾸지 않는다.
	const std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return false; }

	// 실패한 새 World는 한 번도 그리지 않았으므로 렌더 자원을 정리할 필요 없이 버린다.
	std::unique_ptr<World> newWorld = std::make_unique<World>();
	if (!RestoreWorld(*snapshot, *newWorld)) { return false; }

	const ObjectID selectedObjectID = GetSelectedObjectID(selection);
	if (!selection.SetWorld(newWorld.get())) { return false; }
	SelectByObjectID(selection, *newWorld, selectedObjectID);

	// 다음 엔진 갱신에서 BeginPlay를 받고 돌기 시작한다.
	playContext.SetWorld(std::move(newWorld));
	playContext.SetRunning(true);
	playState = EditorPlayState::Playing;
	return true;
}

void EditorWorldSession::StopPlay(EditorSelection& selection)
{
	if (playState == EditorPlayState::Editing) { return; }

	const ObjectID selectedObjectID = GetSelectedObjectID(selection);
	World* editWorld = editContext.GetWorld();
	if (selection.SetWorld(editWorld))
	{
		SelectByObjectID(selection, *editWorld, selectedObjectID);
	}
	else
	{
		// 파괴할 Play World를 계속 관찰하지 않도록 분리한다. nullptr 분리는 실패하지 않는다.
		selection.SetWorld(nullptr);
	}

	// EndPlay와 조명 슬롯 비우기는 SetWorld가 한다. Edit World는 다음 그리기에서 슬롯을 다시 연결한다.
	playContext.SetWorld(nullptr);
	playState = EditorPlayState::Editing;
}

bool EditorWorldSession::SetPaused(bool paused)
{
	if (playState == EditorPlayState::Editing) { return false; }

	playState = paused ? EditorPlayState::Paused : EditorPlayState::Playing;
	// 멈춘 칸은 엔진이 갱신하지 않는다.
	playContext.SetRunning(!paused);
	return true;
}

World* EditorWorldSession::GetActiveWorld()
{
	return GetActiveContext().GetWorld();
}

WorldContext& EditorWorldSession::GetActiveContext()
{
	return playState != EditorPlayState::Editing ? playContext : editContext;
}
