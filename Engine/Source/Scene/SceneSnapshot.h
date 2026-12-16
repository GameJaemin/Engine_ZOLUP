#pragma once

#include "Reflection/TypeRegistry.h"
#include "Core/Math/Transform.h"
#include "ObjectID.h"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

class Component;
class GameObject;
class World;

/**
 * 컴포넌트 하나의 상태다. 타입은 등록부의 이름이고, 속성은 등록 이름과 값을 부모 속성부터 등록 순서대로 담는다.
 * 편집 전용 속성을 뺀 모든 저장 속성이 있다. 파일에서 읽은 것도 파일에 없는 속성은 기본값(MakeDefaultComponentSnapshot)으로 채워져 같은 모양이다.
 * 등록하지 않은 컴포넌트 상태는 담기지 않아 복원하면 기본값이 된다.
 */
struct ComponentSnapshot
{
	std::string typeName;
	std::vector<std::pair<std::string, FieldValue>> fields;
};

/** Prefab 인스턴스 안쪽 객체 하나의 컴포넌트 속성 하나를 원본과 다른 값으로 바꾼 내용이다. */
struct PrefabOverrideSnapshot
{
	// 원본 Prefab 안 대상 객체의 원본 ID다. World에서 쓰는 계산된 ID("직접 소유한 인스턴스의 ID|원본 ID")가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다. 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
	// 등록부의 컴포넌트 타입 이름과 속성 이름이다.
	std::string componentType;
	std::string fieldName;
	FieldValue value;
};

/** Prefab 인스턴스 안쪽 객체 하나의 이름이나 활성 값을 원본과 다르게 바꾼 내용이다. 컴포넌트가 아니라 객체 자체의 값이다. */
struct PrefabObjectOverrideSnapshot
{
	// 원본 Prefab 안 대상 객체의 원본 ID다. World에서 쓰는 계산된 ID가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다(바뀐 이름이 아니다). 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
	// 바뀐 이름이다. 없으면 원본 이름 그대로다.
	std::optional<std::string> name;
	// 바뀐 활성 값(IsActiveSelf)이다. 없으면 원본 값 그대로다.
	std::optional<bool> isActive;
};

/** Prefab 인스턴스에서 지운 원본 객체 하나다. 이 객체와 그 자손은 펼칠 때 만들지 않는다. */
struct PrefabRemovedObjectSnapshot
{
	// 원본 Prefab 안 대상 객체의 원본 ID다. World에서 쓰는 계산된 ID가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다. 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
};

/** Prefab 인스턴스 안쪽 객체 하나에서 원본 컴포넌트 하나를 뗀 내용이다. 펼칠 때 대상 객체에서 그 타입의 컴포넌트를 뺀다. */
struct PrefabRemovedComponentSnapshot
{
	// 원본 Prefab 안 대상 객체의 원본 ID다. World에서 쓰는 계산된 ID가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다. 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
	// 뗀 컴포넌트의 등록부 타입 이름이다.
	std::string componentType;
};

/** Prefab 인스턴스 안쪽 객체 하나에 원본에 없던 컴포넌트를 추가한 내용이다. 펼칠 때 대상 객체의 컴포넌트 끝에 붙인다. */
struct PrefabAddedComponentSnapshot
{
	// 원본 Prefab 안 대상 객체의 원본 ID다. World에서 쓰는 계산된 ID가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다. 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
	// 추가한 컴포넌트의 전체 상태다. 원본에 비교할 값이 없어 차이가 아니라 저장되는 속성을 모두 담는다.
	ComponentSnapshot component;
};

/**
 * Prefab 인스턴스의 안쪽 객체 하나 아래에 나중에 붙인 객체들이다. 펼칠 때 대상 객체의 원본 자식 뒤에 붙인다.
 * 붙인 객체 자체는 같은 목록에 일반 객체로 따로 있으므로, 접힌 목록에서 그 객체의 부모는 childObjectIDs가 아니라 이 항목으로 알 수 있다.
 */
struct PrefabAddedObjectsSnapshot
{
	// 원본 Prefab 안 부모 객체의 원본 ID다. World에서 쓰는 계산된 ID가 아니다.
	ObjectID targetObjectID;
	// 저장할 때 원본 객체의 이름이다. 로그와 파일을 읽는 사람을 위한 참고용이며, 대상은 targetObjectID로만 찾는다.
	// 저장할 때마다 원본의 지금 이름으로 다시 쓰인다.
	std::string targetName;
	// 붙인 순서대로 담는다.
	std::vector<ObjectID> childObjectIDs;
};

/**
 * 객체 목록 안에서 Prefab 인스턴스 하나를 나타낸다. 이 항목의 objectID와 name은 놓았을 때 인스턴스 루트가 받는다.
 * 인스턴스 안쪽 객체는 원본 Prefab에서 가져오므로 담지 않고, 원본과 다른 값만 담는다.
 * 컴포넌트 속성은 overrides, 안쪽 객체의 이름과 활성 값은 objectOverrides, 객체와 컴포넌트의 추가와 제거는 각 목록이 맡는다.
 */
struct PrefabInstanceSnapshot
{
	// 원본 Prefab의 저장소 기준 경로다. .prefab.json 또는 .gltf다.
	std::string prefabPath;
	// 인스턴스 루트의 로컬 Transform(배치)이다. 위치 단위는 cm다.
	Transform transform;
	// 원본과 다른 속성 값이다. 비어 있으면 원본 그대로다.
	std::vector<PrefabOverrideSnapshot> overrides;
	// 안쪽 객체의 이름과 활성 값 차이다. 루트는 이 항목의 GameObjectSnapshot::name과 isActive가 맡는다. 비어 있으면 원본 그대로다.
	std::vector<PrefabObjectOverrideSnapshot> objectOverrides;
	// 지운 원본 객체 중 부모가 남아 있는 것만 담는다. 비어 있으면 원본 객체를 모두 만든다.
	std::vector<PrefabRemovedObjectSnapshot> removedObjects;
	// 남아 있는 원본 객체에서 뗀 원본 컴포넌트다. 객체째 지운 경우는 removedObjects가 맡는다. 비어 있으면 원본 컴포넌트를 모두 둔다.
	std::vector<PrefabRemovedComponentSnapshot> removedComponents;
	// 원본에 없던 컴포넌트다. 원본 객체 순서, 객체 안에서는 붙은 순서로 담는다. 비어 있으면 원본 컴포넌트만 있다.
	std::vector<PrefabAddedComponentSnapshot> addedComponents;
	// 안쪽 객체 아래에 나중에 붙인 객체다. 루트 아래에 붙인 객체는 이 항목의 GameObjectSnapshot::childObjectIDs가 맡는다. 비어 있으면 없다.
	std::vector<PrefabAddedObjectsSnapshot> addedObjects;
};

/** 객체 하나의 상태다. 다른 객체를 가리키는 참조는 속성 값 안의 ObjectID로 담긴다. */
struct GameObjectSnapshot
{
	ObjectID objectID;
	std::string name;
	// Hierarchy 폴더 경로다. /로 구분하고 빈 문자열은 폴더 없음이다. 루트 객체에만 의미가 있으며 Prefab 파일에는 담지 않는다.
	std::string folderPath;
	// 객체 자신의 활성 값(IsActiveSelf)이다. 부모의 값은 담지 않는다.
	bool isActive = true;
	// 자식 순서대로 담는다. 삭제 예정 자식은 빠지며 비어 있으면 자식이 없다.
	std::vector<ObjectID> childObjectIDs;
	// 원본 객체에 붙은 순서대로 담는다. TransformComponent도 이 목록에 담긴다.
	std::vector<ComponentSnapshot> components;
	// 값이 있으면 이 항목은 Prefab 인스턴스이며 components는 비어 있다. 복원 전에 원본 Prefab을 펼쳐 일반 객체로 바꿔야 한다.
	std::optional<PrefabInstanceSnapshot> prefabInstance;
};

/** World 하나의 객체 상태를 메모리에 담는다. */
struct SceneSnapshot
{
	// World 등록 순서다. 부모가 자식보다 뒤에 나올 수 있다.
	std::vector<GameObjectSnapshot> objects;
	// 기본 카메라(World::SetDefaultCamera)를 가진 객체다. 무효면 기본 카메라가 없다. Level 파일 키는 activeCamera다.
	ObjectID defaultCameraObjectID;
	// World의 Hierarchy 폴더 목록이다. 객체가 없는 빈 폴더도 담긴다.
	std::vector<std::string> folderPaths;
};

/**
 * 삭제 예정이 아닌 객체를 컴포넌트 속성 표로 담고, Hierarchy 폴더 목록도 함께 담는다.
 * 파생 GameObject, 등록되지 않았거나 만들 수 없거나 저장되는 속성이 없는 컴포넌트, 같은 타입 컴포넌트 중복,
 * 다른 World나 등록되지 않은 객체 또는 스냅샷 밖을 가리키는 컴포넌트 참조가 있으면 로그를 남기고 nullopt를 반환한다.
 */
[[nodiscard]] std::optional<SceneSnapshot> CaptureWorld(const World& world);

/**
 * component의 저장 속성을 등록 순서대로 담는다. typeInfo는 component의 등록 정보다.
 * 다른 World나 등록되지 않은 객체의 컴포넌트를 가리키는 참조가 있으면 context를 붙여 로그를 남기고 nullopt를 반환한다.
 */
std::optional<ComponentSnapshot> CaptureComponent(const Component& component, const TypeInfo<Component>& typeInfo, std::string_view context);

/**
 * typeInfo 컴포넌트를 새로 만들었을 때의 저장 속성을 담는다. 복원할 때 스냅샷에 없는 속성이 받는 값과 같다.
 * 만들 수 없는 타입이거나 담지 못하면 context를 붙여 로그를 남기고 nullopt를 반환한다.
 */
std::optional<ComponentSnapshot> MakeDefaultComponentSnapshot(const TypeInfo<Component>& typeInfo, std::string_view context);

/** RestoreGameObjects가 복원하는 객체의 컴포넌트 참조로 가리킬 수 있는 범위다. */
enum class SnapshotReferenceScope
{
	// 이번에 만드는 객체만 가리킬 수 있다. 밖을 가리키는 참조가 있으면 실패한다.
	RestoredObjects,
	// world에 이미 있던 객체도 가리킬 수 있다. 가리키는 객체나 컴포넌트가 world에 없으면 실패한다.
	World,
};

/**
 * objects를 world에 만든다. 객체마다 담긴 ObjectID로 등록하므로 world에 같은 ID가 없어야 하며, world가 비어 있지 않아도 된다.
 * 계층, 컴포넌트, 컴포넌트 참조 순서로 복원하고, 참조가 가리킬 수 있는 범위는 referenceScope가 정한다.
 * 성공하면 만든 객체를 objects 순서대로 outCreatedObjects에 담는다.
 * 만든 객체는 생성 중으로 남는다. 호출자는 준비를 마친 뒤 맨 위 객체마다 World::FinishSpawning을 부른다.
 * 실패하면 로그를 남기고 이번에 만든 객체만 삭제 예정으로 표시한 뒤 false를 반환한다. 실제 삭제는 World의 삭제 처리 때 일어난다.
 */
bool RestoreGameObjects(const std::vector<GameObjectSnapshot>& objects, World& world, SnapshotReferenceScope referenceScope, std::vector<GameObject*>& outCreatedObjects);

/**
 * objects의 객체 ID, 자식 목록, 컴포넌트 참조 안의 ID를 newIDs 짝 표대로 바꾼다.
 * 짝 표에 없는 ID(무효 ID나 objects 밖을 가리키는 ID)는 그대로 둔다.
 */
void ReplaceObjectIDs(std::vector<GameObjectSnapshot>& objects, const std::unordered_map<ObjectID, ObjectID>& newIDs);

/** CopyGameObjects의 결과다. ID는 복사할 때의 것이라 World에 만들기 전에 새 ID로 바꿔야 한다. */
struct GameObjectCopy
{
	// 맨 위 객체 하나와 복사할 때의 부모다.
	struct Root
	{
		ObjectID objectID;
		// 무효 ID면 루트 객체였다.
		ObjectID parentObjectID;
	};

	// 맨 위 객체와 그 자손이다. snapshot의 순서를 따르며 Prefab 인스턴스는 펼친 상태 그대로다.
	std::vector<GameObjectSnapshot> objects;
	// snapshot의 순서를 따른다.
	std::vector<Root> roots;
};

/**
 * snapshot에서 rootIDs 객체와 그 자손을 복사한다. snapshot은 바꾸지 않는다.
 * rootIDs 중 다른 rootIDs 객체의 자손은 그 객체와 함께 복사되므로 맨 위 객체로 세지 않는다.
 * rootIDs가 비었거나 snapshot에 없는 ID가 있으면 로그를 남기고 nullopt를 반환한다.
 */
std::optional<GameObjectCopy> CopyGameObjects(const SceneSnapshot& snapshot, const std::vector<ObjectID>& rootIDs);

/**
 * snapshot 안 모든 컴포넌트 참조가 snapshot 안 객체의 해당 타입 컴포넌트를 가리키면 true를 반환한다.
 * 아니면 로그를 남기고 false를 반환한다. 무효 참조(가리키지 않음)는 통과한다.
 */
bool ValidateSnapshotReferences(const SceneSnapshot& snapshot);

/**
 * 객체가 없는 World에 ObjectID를 유지해 복원한다. 컴포넌트 참조 속성은 모든 컴포넌트를 붙인 뒤 연결한다.
 * 성공하면 World의 Hierarchy 폴더 목록을 snapshot의 목록으로 바꾼다.
 * 실패하면 로그를 남기고, 이번에 만든 객체를 모두 지워 빈 World로 되돌린 뒤 false를 반환한다. 폴더 목록은 바꾸지 않는다.
 * 실패 정리에서 삭제를 바로 처리하므로 그 World의 객체 목록을 순회하는 중에는 호출하지 않는다.
 */
[[nodiscard]] bool RestoreWorld(const SceneSnapshot& snapshot, World& world);
