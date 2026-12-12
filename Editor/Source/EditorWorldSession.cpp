#include "EditorWorldSession.h"

#include "AssetManager.h"
#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "EditorSelection.h"
#include "GameObject.h"
#include "Scene/LevelFile.h"
#include "Scene/LevelLoader.h"
#include "ObjectID.h"
#include "Paths.h"
#include "Prefab/Prefab.h"
#include "Scene/SceneSnapshot.h"
#include "World.h"
#include "WorldContext.h"

#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
	// Undo 기록 한 칸에 담는 Edit World의 상태다.
	class LevelUndoState final : public EditorUndoState
	{
	public:
		explicit LevelUndoState(SceneSnapshot inSnapshot)
			: snapshot(std::move(inSnapshot))
		{
		}

		SceneSnapshot snapshot;
	};

	// World를 바꾸기 전에 적어 두는 선택이다. 둘 다 선택 순서대로 담고, objectIDs의 마지막이 대표 객체다.
	struct SelectionRecord
	{
		std::vector<ObjectID> objectIDs;
		std::vector<std::string> folderPaths;
	};

	SelectionRecord RecordSelection(const EditorSelection& selection)
	{
		SelectionRecord record{ .folderPaths = selection.GetSelectedFolderPaths() };
		for (const GameObject* object : selection.GetSelectedGameObjects())
		{
			record.objectIDs.push_back(object->GetObjectID());
		}
		return record;
	}

	// SetWorld로 선택이 비워진 직후에 부른다. world에 없는 ID는 건너뛰므로 그 객체만 선택에서 빠진다.
	// 비어 있는 선택에 서로 다른 객체를 넣으므로 ToggleSelection은 항상 끝에 추가하고, 마지막 ID가 다시 대표 객체가 된다.
	// 폴더 경로는 World 객체가 아니므로 그대로 다시 넣는다. world에 없는 경로는 Hierarchy가 그릴 때 뺀다.
	void RestoreSelection(EditorSelection& selection, World& world, const SelectionRecord& record)
	{
		for (const ObjectID& objectID : record.objectIDs)
		{
			if (GameObject* object = world.FindGameObject(objectID)) { selection.ToggleSelection(object); }
		}
		for (const std::string& folderPath : record.folderPaths) { selection.ToggleFolderSelection(folderPath); }
	}

	// 무효 ID이거나 world에 없으면 선택이 비어 있는 채로 둔다.
	void SelectByObjectID(EditorSelection& selection, World& world, const ObjectID& objectID)
	{
		if (!objectID.IsValid()) { return; }
		if (GameObject* object = world.FindGameObject(objectID)) { selection.Select(object); }
	}
}

EditorWorldSession::EditorWorldSession(WorldContext& inEditContext, WorldContext& inPlayContext, EditorUndoRedo& inUndoRedo, EditorSelection& inSelection)
	: editContext(inEditContext)
	, undoRedo(inUndoRedo)
	, undoSelection(inSelection)
	, playContext(inPlayContext)
{
	editContext.SetRunning(false);
	editContext.SetWorld(std::make_unique<World>(WorldType::Editor));
	// 빈 World가 첫 상태가 된다.
	undoRedo.Register(*this);
	// 게임이 다음 맵을 열면 엔진이 Play 칸의 World를 바꾼다. 선택이 그 옛 World를 볼 때만 새 World로 옮긴다(빈 선택).
	// Play 시작과 정지처럼 세션이 직접 바꾸는 경로는 선택을 먼저 옮기므로 이 알림을 받지 않는다.
	playReplacingSubscription = playContext.SubscribeWorldReplacing([&selection = undoSelection](World& oldWorld, World& newWorld)
		{
			if (selection.GetWorld() != &oldWorld) { return; }
			if (!selection.SetWorld(&newWorld)) { selection.SetWorld(nullptr); }
		});
	// 게임의 "나가기"는 프로그램이 아니라 Play만 끝낸다. 엔진이 World를 도는 중이므로 여기서는 표시만 한다.
	playContext.SetQuitGameHandler([this] { quitGameRequested = true; });
}

EditorWorldSession::~EditorWorldSession()
{
	playContext.SetQuitGameHandler({});
	playContext.UnsubscribeWorldReplacing(playReplacingSubscription);
	undoRedo.Unregister(*this);
}

bool EditorWorldSession::OpenLevel(const std::filesystem::path& levelPath, EditorSelection& selection)
{
	// Edit World를 바꾸면 Play World와 원본이 어긋나므로 Play 중에는 거절한다.
	if (playState != EditorPlayState::Editing) { return false; }

	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::Editor);
	if (!LoadLevel(levelPath, *newWorld).has_value()) { return false; }
	if (!selection.SetWorld(newWorld.get())) { return false; }

	// 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	editContext.SetWorld(std::move(newWorld));
	openedLevelPath = levelPath;
	// 방금 읽은 파일과 Edit World가 같다. 이전 맵의 기록은 이 World에 적용할 수 없으므로 뺀다.
	undoRedo.MarkSaved(*this);
	undoRedo.ResetHistory(*this);

	return true;
}

bool EditorWorldSession::SaveLevel()
{
	// 저장 대상은 Edit World라 Play 중에 저장하면 화면의 Play 상태가 저장된다고 착각할 수 있어 거절한다.
	if (playState != EditorPlayState::Editing || openedLevelPath.empty()) { return false; }

	// 엔진의 자유 함수다. 멤버 함수와 이름이 같아 전역 범위로 부른다.
	if (!::SaveLevel(openedLevelPath, *editContext.GetWorld())) { return false; }

	// 실패하면 파일은 이전 내용 그대로이므로 표시하지 않아 변경이 남은 것으로 둔다.
	undoRedo.MarkSaved(*this);
	return true;
}

void EditorWorldSession::NotifyWorldModified(const World& world)
{
	// Play World의 편집은 Stop에서 사라지므로 저장할 변경이 아니다.
	if (&world != editContext.GetWorld()) { return; }

	undoRedo.MarkEdited(*this);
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
	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::Editor);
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
	undoRedo.MarkEdited(*this);
	return true;
}

bool EditorWorldSession::CopySelectedGameObjects(const EditorSelection& selection)
{
	// Play World의 값은 실행 중에 바뀐 값이라 Edit World에 붙여넣을 사본으로 쓰지 않는다.
	if (playState != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before copying objects");
		return false;
	}

	std::optional<GameObjectCopy> copy = MakeCopyOfSelection(selection);
	if (!copy.has_value()) { return false; }

	copiedGameObjects = std::move(*copy);
	return true;
}

bool EditorWorldSession::PasteCopiedGameObjects(EditorSelection& selection)
{
	// Play World에 만든 객체는 Stop 때 사라지므로 편집으로 착각하지 않게 막는다.
	if (playState != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before pasting objects");
		return false;
	}
	if (!copiedGameObjects.has_value()) { return false; }

	return PasteCopy(*copiedGameObjects, selection);
}

bool EditorWorldSession::DuplicateSelectedGameObjects(EditorSelection& selection)
{
	// 복사와 붙여넣기를 막는 이유와 같다.
	if (playState != EditorPlayState::Editing)
	{
		Log::Write(LogLevel::Warning, "Editor", "Stop play before duplicating objects");
		return false;
	}

	// copiedGameObjects에 넣지 않아 앞서 보관한 사본이 남는다.
	const std::optional<GameObjectCopy> copy = MakeCopyOfSelection(selection);
	if (!copy.has_value()) { return false; }

	return PasteCopy(*copy, selection);
}

std::optional<GameObjectCopy> EditorWorldSession::MakeCopyOfSelection(const EditorSelection& selection) const
{
	AssetManager& assets = AssetManager::Get();
	std::vector<ObjectID> rootIDs;
	for (const GameObject* object : selection.GetSelectedGameObjects())
	{
		// 선택된 조상과 함께 복사되므로 따로 검사하지 않는다.
		if (selection.HasSelectedAncestor(*object)) { continue; }

		// 안쪽 객체의 사본은 원본에 없는 객체가 되고, 붙는 부모도 안쪽 객체이면 맵을 저장할 수 없다.
		// 부모가 인스턴스 루트이면 저장되지만 경우를 나누지 않고 모두 거절한다.
		if (IsInsidePrefabInstance(*object, assets))
		{
			Log::Write(LogLevel::Warning, "Editor", object->GetName() + ": inside a prefab instance, copy the instance root instead");
			return std::nullopt;
		}
		rootIDs.push_back(object->GetObjectID());
	}
	if (rootIDs.empty()) { return std::nullopt; }

	// 실패 이유는 CaptureWorld와 CopyGameObjects가 로그로 남긴다.
	const std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return std::nullopt; }
	return CopyGameObjects(*snapshot, rootIDs);
}

bool EditorWorldSession::PasteCopy(const GameObjectCopy& copy, EditorSelection& selection)
{
	// 실패 이유는 PasteGameObjects가 로그로 남기고, 이번에 만든 객체는 삭제 예정으로 표시된다.
	World& world = *editContext.GetWorld();
	std::vector<GameObject*> roots;
	if (!PasteGameObjects(copy, world, AssetManager::Get(), roots)) { return false; }

	// 사본은 원본과 같은 자리에 겹쳐 생기므로 바로 옮길 수 있게 사본을 선택한다.
	selection.ClearSelection();
	for (GameObject* root : roots)
	{
		selection.ToggleSelection(root);
	}
	NotifyWorldModified(world);
	return true;
}

std::shared_ptr<const EditorUndoState> EditorWorldSession::CaptureUndoState()
{
	// 실패 이유는 CaptureWorld가 로그로 남긴다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return nullptr; }
	return std::make_shared<const LevelUndoState>(std::move(*snapshot));
}

bool EditorWorldSession::RestoreUndoState(const EditorUndoState& state)
{
	// 이 세션이 찍은 상태만 받는다(EditorUndoRedo가 칸마다 찍은 문서를 기억한다).
	const LevelUndoState& levelState = static_cast<const LevelUndoState&>(state);

	// 실패한 새 World는 한 번도 그리지 않았으므로 렌더 자원을 정리할 필요 없이 버린다. 실패 이유는 RestoreWorld가 로그로 남긴다.
	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::Editor);
	if (!RestoreWorld(levelState.snapshot, *newWorld)) { return false; }

	// 객체는 새로 만들어져 주소가 바뀌지만 ObjectID는 같으므로 ID로 다시 선택한다. 그 상태에 없는 객체만 선택에서 빠진다.
	const SelectionRecord selectionRecord = RecordSelection(undoSelection);
	if (!undoSelection.SetWorld(newWorld.get())) { return false; }
	RestoreSelection(undoSelection, *newWorld, selectionRecord);

	// 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	editContext.SetWorld(std::move(newWorld));
	return true;
}

bool EditorWorldSession::ReimportAssetFile(std::string_view assetPath, EditorSelection& selection)
{
	// Play World는 Edit World의 복사본이라, Play 중에 Edit World를 바꾸면 둘이 어긋난다.
	if (playState != EditorPlayState::Editing) { return false; }

	AssetManager& assets = AssetManager::Get();
	const std::string context = std::format("Reimport {}", assetPath);

	// 1) 캐시를 버리기 전에 저장 형식으로 바꾼다. 접기는 옛 Prefab 원본과 비교해 Override만 남기기 때문이다.
	//    실패 이유는 각 함수가 로그로 남기며, 여기서 실패하면 아무것도 버리지 않았다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return false; }
	if (!CollapsePrefabInstances(snapshot->objects, assets, context)) { return false; }
	rapidjson::Document document;
	if (!WriteLevelDocument(*snapshot, assets, document, context)) { return false; }

	// 2) 그 파일과 거기 기대는 캐시를 버린다. 여기부터는 실패해도 캐시를 되돌리지 않는다.
	if (!assets.UnloadAssetFile(assetPath))
	{
		Log::Write(LogLevel::Error, "Editor", context + ": could not resolve the asset path");
		return false;
	}

	// 3) 맵을 열 때와 같은 길(LoadLevel)로 다시 읽는다. 경로가 새 객체나 Missing 객체로 다시 찾아진다.
	std::optional<SceneSnapshot> reloaded = ReadLevelDocument(document, assets, context);
	if (!reloaded.has_value()) { return false; }
	if (!ExpandPrefabInstances(reloaded->objects, nullptr, assets, context)) { return false; }
	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::Editor);
	if (!RestoreWorld(*reloaded, *newWorld)) { return false; }

	const SelectionRecord selectionRecord = RecordSelection(selection);
	if (!selection.SetWorld(newWorld.get())) { return false; }
	RestoreSelection(selection, *newWorld, selectionRecord);
	// 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	editContext.SetWorld(std::move(newWorld));

	// 4) 옛 에셋 객체를 쥔 기록을 비운다. 편집 번호는 그대로라 저장할 변경이 있는지는 바뀌지 않는다.
	copiedGameObjects.reset();
	undoRedo.ResetHistory(*this);
	return true;
}

bool EditorWorldSession::ApplyPrefab(const ObjectID& rootID, EditorSelection& selection)
{
	// Play World는 Edit World의 복사본이라, Play 중에 Edit World를 바꾸면 둘이 어긋난다.
	if (playState != EditorPlayState::Editing) { return false; }

	AssetManager& assets = AssetManager::Get();

	// 1) 새 Prefab 내용과 맵의 저장 형식을 메모리에서 만든다. 다른 인스턴스는 옛 원본과 비교해야 하므로 캐시를 버리기 전에 접는다.
	//    실패 이유는 각 함수가 로그로 남기며, 여기서 실패하면 파일과 캐시는 그대로다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return false; }
	const std::optional<Prefab> prefab = ApplyPrefabInstance(*snapshot, rootID, assets);
	if (!prefab.has_value()) { return false; }
	const std::string context = std::format("Apply prefab {}", prefab->path);
	rapidjson::Document document;
	if (!WriteLevelDocument(*snapshot, assets, document, context)) { return false; }
	std::filesystem::path absolutePath;
	if (!Paths::GetAbsolutePath(prefab->path, absolutePath))
	{
		Log::Write(LogLevel::Error, "Editor", context + ": could not resolve the prefab path");
		return false;
	}

	// 2) 파일을 덮어쓰고 그 파일과 거기 기대는 캐시를 버린다.
	//    다시 읽기가 실패하면 되돌리도록 옛 파일 내용을 먼저 읽어 둔다. 읽지 못하면 되돌릴 수 없으므로 쓰지 않는다.
	std::vector<std::byte> previousBytes;
	if (!FileHelper::ReadAllBytes(absolutePath, previousBytes))
	{
		Log::Write(LogLevel::Error, "Editor", context + ": could not read the current prefab file");
		return false;
	}
	if (!SavePrefabFile(absolutePath, *prefab, assets)) { return false; }

	// 여기부터 실패하면 옛 파일 내용을 다시 쓰고 캐시를 버려, 파일을 Apply 전으로 되돌린다.
	// World는 성공한 뒤에만 바꾸므로 그대로다. 실패 이유는 각 함수가 먼저 로그로 남긴다.
	const auto restorePreviousFile = [&]()
	{
		if (!FileHelper::WriteAllBytes(absolutePath, previousBytes))
		{
			Log::Write(LogLevel::Error, "Editor", context + ": could not restore the previous prefab file, reopen the map");
			return false;
		}
		assets.UnloadAssetFile(prefab->path);
		Log::Write(LogLevel::Warning, "Editor", context + ": restored the previous prefab file");
		return false;
	};
	if (!assets.UnloadAssetFile(prefab->path))
	{
		Log::Write(LogLevel::Error, "Editor", context + ": could not resolve the asset path");
		return restorePreviousFile();
	}

	// 3) 맵을 열 때와 같은 길로 다시 읽는다. 모든 인스턴스가 새 원본으로 펼쳐진다.
	std::optional<SceneSnapshot> reloaded = ReadLevelDocument(document, assets, context);
	if (!reloaded.has_value()) { return restorePreviousFile(); }
	if (!ExpandPrefabInstances(reloaded->objects, nullptr, assets, context)) { return restorePreviousFile(); }
	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::Editor);
	if (!RestoreWorld(*reloaded, *newWorld)) { return restorePreviousFile(); }

	const SelectionRecord selectionRecord = RecordSelection(selection);
	if (!selection.SetWorld(newWorld.get())) { return restorePreviousFile(); }
	RestoreSelection(selection, *newWorld, selectionRecord);
	// 기존 World의 정리(조명 슬롯 비우기)는 SetWorld가 한다.
	editContext.SetWorld(std::move(newWorld));

	// 4) 이 인스턴스의 차이가 원본으로 옮겨져 맵의 저장 내용이 달라졌으므로 저장할 변경이다.
	//    새 번호를 먼저 받아야 Undo 기록의 첫 상태가 이 번호로 남는다. 옛 번호로 남으면 Undo가 저장 상태로 잘못 되돌아갈 수 있다.
	undoRedo.MarkEdited(*this);
	copiedGameObjects.reset();
	undoRedo.ResetHistory(*this);
	return true;
}

bool EditorWorldSession::StartPlay(EditorSelection& selection)
{
	if (playState != EditorPlayState::Editing) { return false; }

	// Capture는 실패 이유를 로그로 남기며 Edit World를 바꾸지 않는다.
	const std::optional<SceneSnapshot> snapshot = CaptureWorld(*editContext.GetWorld());
	if (!snapshot.has_value()) { return false; }

	// 실패한 새 World는 한 번도 그리지 않았으므로 렌더 자원을 정리할 필요 없이 버린다.
	std::unique_ptr<World> newWorld = std::make_unique<World>(WorldType::PlayInEditor);
	if (!RestoreWorld(*snapshot, *newWorld)) { return false; }

	const SelectionRecord selectionRecord = RecordSelection(selection);
	if (!selection.SetWorld(newWorld.get())) { return false; }
	RestoreSelection(selection, *newWorld, selectionRecord);

	// 다음 엔진 갱신에서 BeginPlay를 받고 돌기 시작한다.
	playContext.SetWorld(std::move(newWorld));
	playContext.SetRunning(true);
	playState = EditorPlayState::Playing;
	return true;
}

void EditorWorldSession::StopPlay(EditorSelection& selection)
{
	if (playState == EditorPlayState::Editing) { return; }

	const SelectionRecord selectionRecord = RecordSelection(selection);
	World* editWorld = editContext.GetWorld();
	if (selection.SetWorld(editWorld))
	{
		RestoreSelection(selection, *editWorld, selectionRecord);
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
