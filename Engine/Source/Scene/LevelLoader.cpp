#include "LevelLoader.h"

#include "AssetManager.h"
#include "GameObject.h"
#include "Prefab/Prefab.h"
#include "Scene/LevelFile.h"
#include "Scene/SceneSnapshot.h"
#include "Scene/SnapshotJson.h"
#include "World.h"

#include <memory>
#include <optional>
#include <vector>

std::optional<std::vector<GameObject*>> LoadLevel(const std::filesystem::path& path, World& world)
{
	// 1) 파일을 읽는다. 인스턴스 항목은 아직 펼치지 않아 원본 경로, 배치, 원본과 다른 값만 가진다.
	std::optional<SceneSnapshot> snapshot = LoadLevelFile(path, AssetManager::Get());
	if (!snapshot.has_value()) { return std::nullopt; }

	// 2) 인스턴스를 원본 Prefab의 객체로 펼친다. Level은 다시 놓을 견본이 아니므로 소유 정보는 받지 않는다. 실패 이유는 각 함수가 로그로 남긴다.
	if (!ExpandPrefabInstances(snapshot->objects, nullptr, AssetManager::Get(), PathToText(path))) { return std::nullopt; }

	// 3) 저장된 ID 그대로 복원하고 활성 카메라를 지정한다. 실패하면 RestoreWorld가 world를 빈 상태로 되돌린다.
	if (!RestoreWorld(*snapshot, world)) { return std::nullopt; }

	// 4) 부모가 없는 객체(루트)를 등록 순서대로 빌려준다. 맵 항목 하나가 루트 하나다.
	std::vector<GameObject*> roots;
	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->GetParent() == nullptr)
		{
			roots.push_back(object.get());
		}
	}
	return roots;
}

bool SaveLevel(const std::filesystem::path& path, const World& world)
{
	// 1) 펼친 상태 그대로 찍는다. 실패 이유는 CaptureWorld가 로그로 남긴다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(world);
	if (!snapshot.has_value()) { return false; }

	// 2) 인스턴스를 원본 경로, 배치, 원본과 다른 값만 가진 항목으로 접는다.
	if (!CollapsePrefabInstances(snapshot->objects, AssetManager::Get(), PathToText(path))) { return false; }

	// 3) 파일로 쓴다. 쓰기는 임시 파일에 끝까지 쓴 뒤 이름을 바꾸므로 실패해도 기존 파일이 남는다.
	return SaveLevelFile(path, *snapshot, AssetManager::Get());
}
