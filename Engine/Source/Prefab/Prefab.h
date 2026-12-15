#pragma once

// Prefab 데이터(Prefab), 놓기(InstantiatePrefab, InstantiateModel), 생성기(CreateModelPrefab, CreatePrefabFromWorld),
// 파일 쓰기와 읽기(SavePrefabFile, LoadPrefabFile), 인스턴스 펼치기와 접기(ExpandPrefabInstances, CollapsePrefabInstances),
// 인스턴스 풀기(UnpackPrefabInstance), 인스턴스를 원본에 넣기(ApplyPrefabInstance)를 담는다.

#include "Core/Math/Transform.h"
#include "ObjectID.h"
#include "Scene/SceneSnapshot.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class AssetManager;
class GameObject;
class Material;
class Model;
class World;

/** 중첩 인스턴스가 소유한 객체 하나의 소유 정보다. 그 객체의 ID는 항상 "ownerID|sourceID"의 해시다. */
struct PrefabObjectOwner
{
	// 이 객체를 직접 소유한 중첩 인스턴스 루트의 ID다. 같은 Prefab 안의 ID다.
	ObjectID ownerID;
	// 소유한 인스턴스의 원본 Prefab 안에서 이 객체의 ID다.
	ObjectID sourceID;
};

/**
 * Prefab 하나의 완성된 객체 상태다. objects의 ID는 이 Prefab 안에서만 쓰는 원본 ID이며, 원본 ID를 그대로 World에 등록하지 않는다.
 * 놓거나 펼칠 때 사본의 루트는 인스턴스 ID를, 나머지는 "그 객체를 직접 소유한 인스턴스의 ID|그 인스턴스 원본 안의 ID"의 해시를 받는다.
 * glTF에서 만든 Prefab의 원본 ID는 모델 경로와 노드의 하위 이름(GLTFSceneNode::subAssetName)으로 정해져 불러올 때마다 같다.
 */
struct Prefab
{
	// 등록 순서다. 루트도 이 안에 있다.
	std::vector<GameObjectSnapshot> objects;
	// objects 안에서 루트 객체의 ID다.
	ObjectID rootObjectID;
	// 이 견본을 불러온 저장소 기준 경로다(AssetManager::LoadPrefab이 채움). 비어 있으면 파일에서 오지 않은 견본이며, 놓아도 인스턴스 표시를 붙이지 않는다.
	std::string path;
	// 중첩 인스턴스가 소유한 객체의 소유 정보다. 키는 objects 안의 ID이고, 표에 없는 객체는 이 Prefab이 직접 소유한다.
	// 파일에 저장하지 않으며 ExpandPrefab이 채운다.
	std::unordered_map<ObjectID, PrefabObjectOwner> nestedOwners;
};

/** 프리팹 루트의 배치 값이다. 비어 있는 항목은 프리팹 기본값을 쓴다. */
struct PrefabPlacement
{
	std::optional<std::string> name;
	// 루트의 월드 Transform이다. 위치 단위는 cm다.
	std::optional<Transform> transform;
};

/**
 * prefab의 사본을 world에 만들고 루트를 반환한다. 루트는 새 무작위 ID를, 나머지는 "직접 소유한 인스턴스의 ID|원본 ID"의 해시를 받고,
 * prefab.path가 있으면 루트에 PrefabInstanceComponent가 붙는다. placement에서 지정한 루트 이름과 월드 Transform만 덮어쓴다.
 * world가 플레이 중이면 배치 값을 넣은 뒤 BeginPlay를 넘긴다.
 * World 갱신 중에는 호출하지 않는다. 실패하면 로그를 남기고 이번에 만든 객체를 삭제 예정으로 표시한 뒤 nullptr를 반환한다.
 */
GameObject* InstantiatePrefab(World& world, const Prefab& prefab, const PrefabPlacement& placement);

/**
 * model의 glTF Prefab(AssetManager::LoadPrefab)을 world에 놓고 루트를 반환한다.
 * materialOverrides는 비어 있거나 모델 메시 수와 같아야 하며, nullptr 원소는 모델 기본 재질이다.
 * 놓은 객체의 StaticMeshComponent마다 메시 번호를 찾아 그 메시의 모든 재질 슬롯을 그 번호의 재질로 바꾼다. 바꾼 재질은 실행 중에만 있고 Prefab에는 남지 않는다.
 * world가 플레이 중이면 재질을 바꾼 뒤 BeginPlay를 넘긴다.
 * 실패하면 로그를 남기고 이번에 만든 객체를 삭제 예정으로 표시한 뒤 nullptr를 반환한다.
 */
GameObject* InstantiateModel(World& world, const std::shared_ptr<const Model>& model, const std::vector<std::shared_ptr<const Material>>& materialOverrides, const PrefabPlacement& placement);

/**
 * model의 노드 계층을 root 아래에 객체로 만든다. 메시 노드에 StaticMesh, 클립이 있으면 root에 Animation, 스킨 노드에 Skin을 붙인다.
 * materialOverrides는 비어 있거나 모델 메시 수와 같아야 하며 nullptr 원소는 모델 기본 재질이다. 원소는 그 메시의 모든 재질 슬롯에 지정한다.
 * 성공하면 노드 번호 칸마다 만든 객체를 outNodeObjects에 담는다. 뼈 노드처럼 객체를 만들지 않은 노드는 nullptr다.
 * 실패하면 이번에 만든 노드 중 root 아래에 연결하지 못한 것만 삭제 예정으로 표시하고 false를 반환한다. 나머지 정리는 호출자가 한다.
 */
bool BuildModelHierarchy(GameObject& root, const std::shared_ptr<const Model>& model, const std::vector<std::shared_ptr<const Material>>& materialOverrides, std::vector<GameObject*>& outNodeObjects);

/**
 * world의 객체를 모두 찍어 root를 루트로 하는 Prefab 객체 상태로 만든다. world에는 root와 그 자손만 있어야 한다. 객체의 폴더 경로는 담지 않는다.
 * 실패하면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<Prefab> CreatePrefabFromWorld(const World& world, const GameObject& root);

/** path가 glTF 모델 원본(.gltf, 대소문자 무시)이면 true다. 모델 원본은 Prefab으로 읽기만 하고 Prefab 파일로 쓰지 않는다. */
bool IsModelPrefabPath(std::string_view path);

/**
 * glTF model을 Prefab 객체 상태로 만든다. 모델 이름의 루트 아래에 모델 노드 계층이 붙는다.
 * 임시 World에 객체를 만든 뒤 찍으므로 JoltRuntime 초기화 뒤 메인 스레드에서 부른다. 실패하면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<Prefab> CreateModelPrefab(const std::shared_ptr<const Model>& model, const std::vector<std::shared_ptr<const Material>>& materialOverrides);

/**
 * prefab을 path(절대 경로)에 저장한다. 맨 위 항목은 rootObject와 objects이며 UTF-8, CRLF, 탭 들여쓰기로 쓴다.
 * 에셋 참조를 저장할 수 없거나 파일을 쓰지 못하면 로그를 남기고 false를 반환하며, 기존 파일은 그대로다.
 */
bool SavePrefabFile(const std::filesystem::path& path, const Prefab& prefab, AssetManager& assets);

/**
 * path(절대 경로)의 Prefab 파일을 읽는다. 인스턴스 항목은 펼치지 않고 그대로 담는다(펼치기는 ExpandPrefabInstances).
 * JSON이 아니거나, 맨 위에 rootObject와 objects 외의 항목이 있거나, 루트가 objects 안에 없거나 다른 객체의 자식이거나, 객체를 읽지 못하면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<Prefab> LoadPrefabFile(const std::filesystem::path& path, AssetManager& assets);

/**
 * objects 안의 Prefab 인스턴스 항목을 원본 Prefab의 객체로 바꾼다. 인스턴스 루트는 항목의 ID, 이름, 배치를 받고
 * 항목의 children은 원본 루트 자식 뒤에 붙는다. 안쪽 객체 ID는 직접 소유한 인스턴스의 ID와 원본 ID로 계산해 불러올 때마다 같다.
 * outNestedOwners가 있으면 펼친 안쪽 객체(인스턴스 루트 제외)의 소유 정보를 담는다. Prefab은 ExpandPrefab이 Prefab::nestedOwners를 넘긴다.
 * 인스턴스 루트에는 원본 경로를 담은 PrefabInstanceComponent가 붙는다. 항목의 removedObjects에 적힌 원본 객체와 그 자손은 만들지 않는다.
 * 항목의 removedComponents에 적힌 원본 컴포넌트는 빼고, addedComponents는 그다음 대상 객체의 컴포넌트 끝에 붙이며, 대상이 없거나 함께 붙일 수 없는 타입이 이미 있으면 경고 후 그 항목만 건너뛴다.
 * 항목의 objectOverrides는 대상 안쪽 객체의 이름과 활성 값을 바꾸며, 대상이 없으면 경고 후 그 항목만 건너뛴다.
 * 항목의 addedObjects에 적힌 객체는 대상 안쪽 객체의 자식 끝에 붙고, 대상이 없으면 경고 후 인스턴스 루트의 자식 끝에 붙는다.
 * 원본을 읽지 못하거나 순환 참조면 로그를 남기고 false를 반환하며, 이때 objects는 쓰지 않아야 한다.
 */
bool ExpandPrefabInstances(std::vector<GameObjectSnapshot>& objects, std::unordered_map<ObjectID, PrefabObjectOwner>* outNestedOwners, AssetManager& assets, std::string_view context);

/**
 * 파일 모양의 prefab(인스턴스 항목 포함)을 놓을 수 있는 모양으로 바꾼다. 인스턴스를 펼치고 nestedOwners를 채운다.
 * 실패하면 로그를 남기고 false를 반환하며, 이때 prefab은 쓰지 않아야 한다.
 */
bool ExpandPrefab(Prefab& prefab, AssetManager& assets, std::string_view context);

/**
 * objects 안에서 PrefabInstanceComponent가 붙은 바깥 인스턴스 루트마다, 원본 Prefab에서 계산한 안쪽 객체를 빼고 루트를 인스턴스 항목으로 바꾼다.
 * 항목은 루트의 ID, 이름, 활성 값, 원본 경로, 루트 TransformComponent의 배치를 받고, 원본에 없는 루트의 자식은 children으로 남는다.
 * 원본과 다른 기존 컴포넌트 속성 값은 overrides로, 지운 안쪽 객체는 맨 위 객체만 removedObjects로, 남은 객체에서 뗀 원본 컴포넌트는 removedComponents로, 원본에 없던 컴포넌트는 전체 값으로 addedComponents로 남긴다.
 * 안쪽 객체(루트 제외)의 이름이나 활성 값이 원본과 다르면 바뀐 값만 objectOverrides로 남긴다.
 * 안쪽 객체에 나중에 붙인 자식은 addedObjects로 남기며, 그 자식 객체는 목록에 일반 객체로 남는다.
 * 원본을 읽지 못하면 로그를 남기고 false를 반환하며, 이때 objects는 쓰지 않아야 한다.
 */
bool CollapsePrefabInstances(std::vector<GameObjectSnapshot>& objects, AssetManager& assets, std::string_view context);

/** 인스턴스 풀기의 범위다. */
enum class PrefabUnpackMode
{
	// 이 루트의 표시만 뗀다. 안쪽에 든 중첩 인스턴스는 인스턴스로 남는다.
	OneLevel,
	// 이 루트와 안쪽에 든 모든 중첩 인스턴스의 표시를 뗀다. 나중에 붙인 별도 인스턴스는 그대로 둔다.
	Completely,
};

/**
 * object가 다른 Prefab 인스턴스의 안쪽 객체(원본에서 온 객체)이면 true를 반환한다. 나중에 붙인 객체는 안쪽이 아니다.
 * 조상 중 표시가 붙은 루트마다 원본을 불러와 안쪽 ID를 계산해 비교한다. 원본을 읽지 못하면 로그를 남기고 true를 반환한다.
 */
bool IsInsidePrefabInstance(const GameObject& object, AssetManager& assets);

/**
 * instanceRoot(PrefabInstanceComponent가 붙은 루트)의 안쪽 객체 ID를 모은다. 루트와 나중에 붙인 객체는 들지 않는다.
 * 표시가 없거나 원본을 읽지 못하면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<std::unordered_set<ObjectID>> CollectPrefabInstanceInnerIDs(const GameObject& instanceRoot, AssetManager& assets);

/**
 * root의 Prefab 인스턴스 연결을 끊어 일반 객체로 바꾼다. 객체, ID, 값은 그대로이고 PrefabInstanceComponent만 떼므로 다음 저장부터 일반 객체로 저장된다.
 * root에 표시가 없거나, 다른 인스턴스의 안쪽 객체이거나, 원본을 읽지 못하면 아무것도 바꾸지 않고 로그를 남긴 뒤 false를 반환한다.
 * 컴포넌트 목록 순회 중에는 호출하지 않는다.
 */
bool UnpackPrefabInstance(GameObject& root, PrefabUnpackMode mode, AssetManager& assets);

/** CreatePrefabFromSubtree의 결과다. */
struct PrefabFromSubtree
{
	// 파일에 쓸 모양이다. 원본 ID는 새로 뽑았고, 자손 중 인스턴스는 인스턴스 항목(중첩)으로 접혀 있다. path는 받은 경로다.
	Prefab prefab;
	// snapshot 안 옛 ID에서 이 Prefab 안 ID로 가는 표다. 자손 인스턴스의 안쪽 객체는 새 Prefab을 펼칠 때 받을 ID로 간다.
	std::unordered_map<ObjectID, ObjectID> prefabIDByOldID;
};

/**
 * snapshot 안 rootID 객체와 그 자손으로 저장소 기준 경로 prefabPath의 Prefab을 만든다. snapshot과 파일은 바꾸지 않는다.
 * 루트가 없거나, 루트가 인스턴스 루트이거나 다른 인스턴스의 안쪽이거나, 자손이 바깥 객체를 참조하거나,
 * 원본을 읽지 못하거나 접기에 실패하면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<PrefabFromSubtree> CreatePrefabFromSubtree(const SceneSnapshot& snapshot, ObjectID rootID, const std::string& prefabPath, AssetManager& assets);

/**
 * snapshot에서 rootID 객체와 자손(created.prefabIDByOldID의 키)을 created.prefab의 인스턴스로 바꾼다. Prefab 파일은 없어도 된다.
 * 인스턴스 루트는 rootID를 그대로 쓰고 안쪽은 계산된 ID를 받으며, 밖의 참조와 활성 카메라도 새 ID로 바꾼다.
 * 루트가 없거나 펼치기에 실패하거나 짝 표의 ID가 펼친 결과에 없으면 로그를 남기고 snapshot을 바꾸지 않은 채 false를 반환한다.
 */
bool ReplaceSubtreeWithInstance(SceneSnapshot& snapshot, ObjectID rootID, const PrefabFromSubtree& created, AssetManager& assets);

/**
 * 펼친 snapshot 안 인스턴스 루트 rootID의 지금 상태로 그 원본 Prefab의 새 파일 모양을 만들어 반환한다. 파일은 바꾸지 않는다.
 * 원본에서 온 객체는 원본 ID를 그대로 써서 다른 맵의 Override가 계속 대상을 찾고, 나중에 붙인 객체만 새 ID를 받는다.
 * 원본 루트의 이름, 활성 값, Transform은 원본 값을 지킨다.
 * 성공하면 snapshot은 파일 모양(접힌 상태)이 되며, 이 인스턴스는 차이가 없는 항목이고 다른 인스턴스는 지금 캐시의 원본과 비교해 접힌다.
 * 루트가 없거나 인스턴스 루트가 아니거나 원본이 모델(IsModelPrefabPath)이거나 다른 인스턴스의 안쪽이거나, 자손이 바깥 객체를 참조하거나,
 * 새 원본이 파일에 적힌 경로를 따라 자기 파일을 다시 읽게 되거나(지운 중첩 인스턴스 포함), 따라간 Prefab 파일을 읽지 못하거나, 원본을 읽지 못하거나 접기에 실패하면
 * 로그를 남기고 snapshot을 바꾸지 않은 채 nullopt를 반환한다.
 */
std::optional<Prefab> ApplyPrefabInstance(SceneSnapshot& snapshot, ObjectID rootID, AssetManager& assets);

/**
 * copy의 객체를 새 ID로 world에 만든다. Prefab 인스턴스는 인스턴스로 남는다. copy의 맨 위 객체는 다른 인스턴스의 안쪽 객체가 아니어야 한다.
 * 맨 위 객체는 복사할 때의 부모가 world에 있고 삭제 예정이 아니면 그 자식 끝에 붙고, 아니면 루트가 된다. 로컬 Transform은 그대로다.
 * 함께 복사한 객체를 가리키던 참조는 사본을 가리키고, 그 밖의 참조는 world의 같은 객체를 그대로 가리킨다.
 * world가 플레이 중이면 부모에 붙인 뒤 BeginPlay를 넘긴다.
 * 성공하면 만든 맨 위 객체를 copy.roots 순서대로 outRoots에 담는다.
 * copy가 비었거나, 원본 Prefab을 읽지 못하거나, 참조가 가리키는 객체나 컴포넌트가 world에 없으면 로그를 남기고 false를 반환한다.
 * 이때 이번에 만든 객체는 삭제 예정으로만 표시되며 실제 삭제는 World의 삭제 처리 때 일어난다.
 */
bool PasteGameObjects(const GameObjectCopy& copy, World& world, AssetManager& assets, std::vector<GameObject*>& outRoots);
