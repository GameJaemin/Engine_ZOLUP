#include "SceneSnapshot.h"

#include "Component/CameraComponent.h"
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"
#include "Core/Log.h"
#include "GameObject.h"
#include "World.h"

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
	/** object 하나를 속성 표로 담아 snapshot 끝에 더한다. 담을 수 없는 객체나 컴포넌트를 만나면 로그를 남기고 false를 반환한다. */
	bool CaptureGameObject(const GameObject& object, SceneSnapshot& snapshot)
	{
		// 파생 타입은 생성자가 붙이는 컴포넌트와 자체 상태가 있어 기본 객체로 바꿔 담지 않는다.
		if (typeid(object) != typeid(GameObject))
		{
			Log::Write(LogLevel::Error, "Snapshot", std::format("{}: derived GameObject type is not supported", object.GetName()));
			return false;
		}

		GameObjectSnapshot data{ .objectID = object.GetObjectID(), .name = object.GetName(), .folderPath = object.GetFolderPath(), .isActive = object.IsActiveSelf() };
		for (const GameObject* child : object.GetChildren())
		{
			// 삭제 요청은 자손에게 전파되므로 담는 객체의 부모는 항상 함께 담긴다. 삭제 예정 자식만 빼면 된다.
			if (child->IsPendingDestroy()) { continue; }
			data.childObjectIDs.push_back(child->GetObjectID());
		}

		const TypeRegistry<Component>& registry = TypeRegistry<Component>::Get();
		std::unordered_set<const TypeInfo<Component>*> capturedTypes;
		for (const std::unique_ptr<Component>& component : object.GetComponents())
		{
			const TypeInfo<Component>* typeInfo = registry.Find(*component);
			if (typeInfo == nullptr)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: unregistered component {}", object.GetName(), typeid(*component).name()));
				return false;
			}
			if (!typeInfo->create)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: component {} cannot be created", object.GetName(), typeInfo->name));
				return false;
			}
			// 저장되는 속성이 없는 타입은 상태를 옮길 수 없으므로 빈 컴포넌트로 바꿔 담지 않는다.
			if (!TypeRegistry<Component>::HasSavedField(*typeInfo))
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: component {} has no saved fields", object.GetName(), typeInfo->name));
				return false;
			}
			// 컴포넌트 참조는 "같은 객체에 같은 타입은 하나"라는 규칙에 기대므로 중복을 거부한다.
			if (!capturedTypes.insert(typeInfo).second)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: duplicate {}", object.GetName(), typeInfo->name));
				return false;
			}

			std::optional<ComponentSnapshot> componentData = CaptureComponent(*component, *typeInfo, object.GetName());
			if (!componentData.has_value()) { return false; }
			data.components.push_back(std::move(*componentData));
		}

		snapshot.objects.push_back(std::move(data));
		return true;
	}

	// 스냅샷 안의 객체를 ID로 찾는 표다. 값은 스냅샷 안 객체의 주소라 스냅샷이 살아 있는 동안만 쓴다.
	using ObjectSnapshotMap = std::unordered_map<ObjectID, const GameObjectSnapshot*>;

	/** 스냅샷의 객체를 ID로 찾는 표를 만든다. */
	ObjectSnapshotMap MapObjectsByID(const SceneSnapshot& snapshot)
	{
		ObjectSnapshotMap objectsByID;
		for (const GameObjectSnapshot& object : snapshot.objects) { objectsByID.emplace(object.objectID, &object); }
		return objectsByID;
	}

	/** typeName 타입이 required 타입이거나 그 파생이면 true를 반환한다. 등록부의 부모 연결을 따라 올라가며 확인한다. */
	bool IsTypeOrDerived(const std::string& typeName, const TypeInfo<Component>& required)
	{
		const TypeInfo<Component>* current = TypeRegistry<Component>::Get().FindByName(typeName);
		while (current != nullptr)
		{
			if (current == &required) { return true; }
			current = current->parent;
		}
		return false;
	}

	/** reference가 가리키지 않거나, 스냅샷 안의 객체이며 그 객체에 해당 타입 컴포넌트가 있으면 true를 반환한다. */
	bool IsReferenceInSnapshot(const ComponentReference& reference, const ObjectSnapshotMap& objectsByID)
	{
		if (!reference.objectID.IsValid()) { return true; }

		const auto foundObject = objectsByID.find(reference.objectID);
		const TypeInfo<Component>* required = TypeRegistry<Component>::Get().FindByType(reference.componentType);
		if (foundObject == objectsByID.end() || required == nullptr) { return false; }

		for (const ComponentSnapshot& component : foundObject->second->components)
		{
			if (IsTypeOrDerived(component.typeName, *required)) { return true; }
		}
		return false;
	}

	/** value 안의 컴포넌트 참조가 모두 스냅샷 안을 가리키면 true를 반환한다. 목록이면 원소마다 확인하고, 참조가 아니면 true다. */
	bool AreReferencesInSnapshot(const FieldValue& value, const ObjectSnapshotMap& objectsByID)
	{
		if (const ComponentReference* reference = std::get_if<ComponentReference>(&value))
		{
			return IsReferenceInSnapshot(*reference, objectsByID);
		}

		const FieldList* list = std::get_if<FieldList>(&value);
		if (list == nullptr) { return true; }

		for (const FieldScalar& element : list->elements)
		{
			const ComponentReference* reference = std::get_if<ComponentReference>(&element);
			if (reference != nullptr && !IsReferenceInSnapshot(*reference, objectsByID)) { return false; }
		}
		return true;
	}

}

// Capture에서는 다른 World나 등록되지 않은 객체를 가리킨 참조가 속성을 담을 때(field.get) 이미 걸러지므로, 여기서는 스냅샷 안인지만 본다.
bool ValidateSnapshotReferences(const SceneSnapshot& snapshot)
{
	const ObjectSnapshotMap objectsByID = MapObjectsByID(snapshot);

	for (const GameObjectSnapshot& object : snapshot.objects)
	{
		for (const ComponentSnapshot& component : object.components)
		{
			for (const std::pair<std::string, FieldValue>& field : component.fields)
			{
				if (AreReferencesInSnapshot(field.second, objectsByID)) { continue; }

				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}.{} refers to a component outside the snapshot", object.name, component.typeName, field.first));
				return false;
			}
		}
	}
	return true;
}

namespace
{
	/** object에 이미 붙은 컴포넌트 중 실제 타입이 typeInfo인 것을 찾는다. 생성자가 붙인 Transform처럼 새로 만들면 중복되는 경우에 쓴다. 없으면 nullptr을 반환한다. */
	Component* FindAttachedComponent(GameObject& object, const TypeInfo<Component>& typeInfo)
	{
		const TypeRegistry<Component>& registry = TypeRegistry<Component>::Get();
		for (const std::unique_ptr<Component>& component : object.GetComponents())
		{
			if (registry.Find(*component) == &typeInfo) { return component.get(); }
		}
		return nullptr;
	}

	/**
	 * object에 컴포넌트 하나를 복원한다. 이미 같은 타입이 붙어 있으면 그것에 쓰고, 아니면 만들어서 속성을 쓴 뒤 붙인다.
	 * 컴포넌트 참조 속성은 건너뛰며, 모든 컴포넌트를 붙인 뒤 따로 쓴다. 실패하면 로그를 남기고 false를 반환한다.
	 */
	bool RestoreComponent(GameObject& object, const ComponentSnapshot& data)
	{
		const TypeInfo<Component>* typeInfo = TypeRegistry<Component>::Get().FindByName(data.typeName);
		if (typeInfo == nullptr || !typeInfo->create)
		{
			Log::Write(LogLevel::Error, "Snapshot", std::format("{}: cannot create component {}", object.GetName(), data.typeName));
			return false;
		}

		// 생성자가 이미 붙인 Transform처럼 같은 타입이 있으면 새로 만들지 않는다.
		Component* target = FindAttachedComponent(object, *typeInfo);
		std::unique_ptr<Component> created;
		if (target == nullptr)
		{
			created = typeInfo->create();
			target = created.get();
		}

		for (const std::pair<std::string, FieldValue>& field : data.fields)
		{
			const FieldInfo<Component>* fieldInfo = TypeRegistry<Component>::FindField(*typeInfo, field.first);
			if (fieldInfo == nullptr)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {} has no field {}", object.GetName(), data.typeName, field.first));
				return false;
			}
			// 컴포넌트 참조는 모든 컴포넌트를 붙인 뒤 RestoreDeferredFields가 쓴다.
			if (TypeRegistry<Component>::IsReferenceField(*fieldInfo)) { continue; }
			if (!fieldInfo->set(*target, field.second))
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}.{} rejected the value", object.GetName(), data.typeName, field.first));
				return false;
			}
		}

		// 붙이기 전에 값을 채워, 붙일 때 호출되는 OnRegister가 완성된 값을 보게 한다.
		if (created != nullptr) { object.AddComponent(std::move(created)); }
		return true;
	}

	/** value 안의 컴포넌트 참조마다 visit을 부른다. 목록이면 참조인 원소마다 부른다. Value는 FieldValue이며 const일 수 있다. */
	template <typename Value, typename Visit>
	void ForEachComponentReference(Value& value, Visit&& visit)
	{
		if (auto* reference = std::get_if<ComponentReference>(&value))
		{
			visit(*reference);
			return;
		}
		if (auto* list = std::get_if<FieldList>(&value))
		{
			for (auto& element : list->elements)
			{
				if (auto* reference = std::get_if<ComponentReference>(&element))
				{
					visit(*reference);
				}
			}
		}
	}

	/**
	 * object에 이미 붙은 컴포넌트에 컴포넌트 참조 속성만 쓴다. 모든 컴포넌트를 붙인 뒤 부른다.
	 * referenceScope가 RestoredObjects면 참조는 createdByID에 있는 객체(이번에 만든 객체)만 가리켜야 한다. 실패하면 로그를 남기고 false를 반환한다.
	 */
	bool RestoreDeferredFields(GameObject& object, const ComponentSnapshot& data, const std::unordered_map<ObjectID, GameObject*>& createdByID, SnapshotReferenceScope referenceScope)
	{
		// RestoreComponent가 같은 이름으로 타입과 속성을 찾고 컴포넌트를 붙인 뒤에만 부르므로 셋 다 있다.
		const TypeInfo<Component>& typeInfo = *TypeRegistry<Component>::Get().FindByName(data.typeName);
		Component& target = *FindAttachedComponent(object, typeInfo);

		for (const std::pair<std::string, FieldValue>& field : data.fields)
		{
			const FieldInfo<Component>& fieldInfo = *TypeRegistry<Component>::FindField(typeInfo, field.first);
			if (!TypeRegistry<Component>::IsReferenceField(fieldInfo)) { continue; }

			// set은 World 전체에서 ID를 찾아 연결하므로, 범위가 RestoredObjects면 쓰기 전에 이번에 만든 객체만 가리키는지 확인한다. 무효 ID는 가리키지 않는 상태라 통과한다.
			bool insideObjects = true;
			ForEachComponentReference(field.second, [&](const ComponentReference& reference)
			{
				if (reference.objectID.IsValid() && !createdByID.contains(reference.objectID))
				{
					insideObjects = false;
				}
			});
			if (referenceScope == SnapshotReferenceScope::RestoredObjects && !insideObjects)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}.{} refers to an object outside the restored objects", object.GetName(), data.typeName, field.first));
				return false;
			}

			if (!fieldInfo.set(target, field.second))
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}.{} could not connect the reference", object.GetName(), data.typeName, field.first));
				return false;
			}
		}
		return true;
	}

	/** objects를 world에 만든다. 실패하면 이미 만든 객체를 created에 남긴 채 false를 반환하며 정리는 호출자가 한다. */
	bool RestoreObjects(const std::vector<GameObjectSnapshot>& objects, World& world, SnapshotReferenceScope referenceScope, std::vector<GameObject*>& created)
	{
		// 이번에 만든 객체만 찾는 표다. world에 원래 있던 객체를 자식으로 붙이거나 컴포넌트를 쓰지 않게 한다.
		std::unordered_map<ObjectID, GameObject*> createdByID;

		// 펼치지 않은 Prefab 인스턴스는 컴포넌트가 없어 빈 객체로 만들어지므로 객체를 만들기 전에 거절한다.
		for (const GameObjectSnapshot& data : objects)
		{
			if (data.prefabInstance.has_value())
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: prefab instance must be expanded before restore", data.name));
				return false;
			}
		}

		// 1) 모든 객체를 배열 순서대로 만들고 저장된 ID로 등록한다. 등록 순서가 원본과 같아진다.
		//    계층 연결은 등록된 객체끼리만 가능하므로 모두 등록한 뒤에 한다.
		for (const GameObjectSnapshot& data : objects)
		{
			std::unique_ptr<GameObject> object = std::make_unique<GameObject>(world);
			object->SetName(data.name);
			// 아직 부모가 없어 항상 받아들인다. 자식에 적힌 폴더는 2)의 SetParent가 비운다.
			object->SetFolderPath(data.folderPath);
			object->SetActive(data.isActive);
			// 부모, 컴포넌트, 참조를 모두 채운 뒤 호출자가 FinishSpawning으로 시작하게 생성 중으로 등록한다.
			GameObject* added = world.AddGameObjectDeferred(std::move(object), data.objectID);
			if (added == nullptr)
			{
				Log::Write(LogLevel::Error, "Snapshot", std::format("{}: could not register ObjectID {}", data.name, data.objectID.ToString()));
				return false;
			}
			created.push_back(added);
			createdByID.emplace(data.objectID, added);
		}

		// 2) SetParent는 자식을 부모 목록 끝에 붙이므로 각 부모의 자식 목록 순서대로 붙이면 자식 순서가 원본과 같아진다.
		for (const GameObjectSnapshot& data : objects)
		{
			GameObject* parent = createdByID.at(data.objectID);
			for (const ObjectID& childObjectID : data.childObjectIDs)
			{
				const auto foundChild = createdByID.find(childObjectID);
				GameObject* child = foundChild != createdByID.end() ? foundChild->second : nullptr;
				// 목록 밖의 객체이거나, 이미 부모가 있으면(두 부모의 자식 목록에 있는 손상된 데이터) 실패한다. 순환은 SetParent가 거절한다.
				if (child == nullptr || child->GetParent() != nullptr || !child->SetParent(parent))
				{
					Log::Write(LogLevel::Error, "Snapshot", std::format("{}: could not attach child {}", data.name, childObjectID.ToString()));
					return false;
				}
			}
		}

		// 3) 컴포넌트를 담긴 순서(원본 객체의 컴포넌트 순서)대로 복원한다. 컴포넌트 참조 속성은 아직 쓰지 않는다.
		for (const GameObjectSnapshot& data : objects)
		{
			GameObject& object = *createdByID.at(data.objectID);
			for (const ComponentSnapshot& component : data.components)
			{
				if (!RestoreComponent(object, component)) { return false; }
			}
		}

		// 4) 모든 컴포넌트를 붙인 뒤 컴포넌트 참조 속성을 쓴다. 가리킬 컴포넌트가 이제 모두 있다.
		for (const GameObjectSnapshot& data : objects)
		{
			GameObject& object = *createdByID.at(data.objectID);
			for (const ComponentSnapshot& component : data.components)
			{
				if (!RestoreDeferredFields(object, component, createdByID, referenceScope)) { return false; }
			}
		}
		return true;
	}

	/** cameraObjectID 객체의 카메라를 기본 카메라로 정한다. 무효 ID면 정하지 않고 true다. 객체나 카메라가 없으면 로그를 남기고 false를 반환한다. */
	bool RestoreDefaultCamera(const ObjectID& cameraObjectID, World& world)
	{
		if (!cameraObjectID.IsValid()) { return true; }

		GameObject* owner = world.FindGameObject(cameraObjectID);
		CameraComponent* camera = owner != nullptr ? owner->GetComponent<CameraComponent>() : nullptr;
		if (camera == nullptr || !world.SetDefaultCamera(camera))
		{
			Log::Write(LogLevel::Error, "Snapshot", std::format("could not activate camera of {}", cameraObjectID.ToString()));
			return false;
		}
		return true;
	}
}

std::optional<ComponentSnapshot> CaptureComponent(const Component& component, const TypeInfo<Component>& typeInfo, std::string_view context)
{
	ComponentSnapshot data{ .typeName = typeInfo.name };
	bool allFieldsCaptured = true;
	TypeRegistry<Component>::ForEachField(typeInfo, [&](const FieldInfo<Component>& field)
	{
		// 편집 전용 속성의 상태는 저장되는 다른 속성에 담겨 있으므로 담지 않는다.
		if (!allFieldsCaptured || field.isTransient) { return; }

		// 비어 있으면 다른 World나 등록되지 않은 객체의 컴포넌트를 가리키는 참조가 있다. 빈 참조로 바꿔 담지 않는다.
		std::optional<FieldValue> value = field.get(component);
		if (!value.has_value())
		{
			Log::Write(LogLevel::Error, "Snapshot", std::format("{}: {}.{} refers to a component outside this world", context, typeInfo.name, field.name));
			allFieldsCaptured = false;
			return;
		}
		data.fields.emplace_back(field.name, std::move(*value));
	});
	if (!allFieldsCaptured) { return std::nullopt; }
	return data;
}

std::optional<ComponentSnapshot> MakeDefaultComponentSnapshot(const TypeInfo<Component>& typeInfo, std::string_view context)
{
	if (!typeInfo.create)
	{
		Log::Write(LogLevel::Error, "Snapshot", std::format("{}: component {} cannot be created", context, typeInfo.name));
		return std::nullopt;
	}
	// World에 붙이지 않은 컴포넌트다. 빈 컴포넌트 참조는 무효 ID로 담기므로 World 없이도 담을 수 있다.
	const std::unique_ptr<Component> component = typeInfo.create();
	return CaptureComponent(*component, typeInfo, context);
}

std::optional<SceneSnapshot> CaptureWorld(const World& world)
{
	SceneSnapshot snapshot;
	// 등록 순서가 Tick 순서이므로 계층이 아니라 World 목록 순서대로 담는다.
	for (const std::unique_ptr<GameObject>& object : world.GetGameObjects())
	{
		if (object->IsPendingDestroy()) { continue; }
		if (!CaptureGameObject(*object, snapshot)) { return std::nullopt; }
	}
	if (!ValidateSnapshotReferences(snapshot)) { return std::nullopt; }

	// 요청 카메라(Play 중 컷신 카메라 등)가 아니라 레벨의 기본 카메라를 담는다.
	if (const CameraComponent* camera = world.GetDefaultCamera())
	{
		const GameObject* owner = camera->GetGameObject();
		// 삭제 예정 객체는 담지 않으므로 그 카메라도 활성으로 담지 않는다.
		if (!owner->IsPendingDestroy()) { snapshot.defaultCameraObjectID = owner->GetObjectID(); }
	}
	snapshot.folderPaths = world.GetFolderPaths();
	return snapshot;
}

bool RestoreGameObjects(const std::vector<GameObjectSnapshot>& objects, World& world, SnapshotReferenceScope referenceScope, std::vector<GameObject*>& outCreatedObjects)
{
	std::vector<GameObject*> created;
	created.reserve(objects.size());
	if (!RestoreObjects(objects, world, referenceScope, created))
	{
		// 이번에 만든 객체만 삭제 예정으로 표시한다. 원래 있던 객체는 건드리지 않는다. 이미 표시된 자손은 다시 표시해도 된다.
		for (GameObject* object : created)
		{
			world.DestroyGameObject(object);
		}
		return false;
	}

	outCreatedObjects = std::move(created);
	return true;
}

void ReplaceObjectIDs(std::vector<GameObjectSnapshot>& objects, const std::unordered_map<ObjectID, ObjectID>& newIDs)
{
	// 짝 표에 있으면 새 ID로 바꾼다. 없으면(무효 ID나 목록 밖) 그대로 둔다.
	const auto replace = [&newIDs](ObjectID& objectID)
	{
		const auto found = newIDs.find(objectID);
		if (found != newIDs.end())
		{
			objectID = found->second;
		}
	};

	// 짝 표가 미리 다 만들어져 들어오므로 자기 ID, 자식 목록, 컴포넌트 참조를 한 바퀴에 바꿔도 된다.
	for (GameObjectSnapshot& data : objects)
	{
		replace(data.objectID);
		for (ObjectID& childObjectID : data.childObjectIDs)
		{
			replace(childObjectID);
		}

		for (ComponentSnapshot& component : data.components)
		{
			for (std::pair<std::string, FieldValue>& field : component.fields)
			{
				ForEachComponentReference(field.second, [&replace](ComponentReference& reference) { replace(reference.objectID); });
			}
		}
	}
}

std::optional<GameObjectCopy> CopyGameObjects(const SceneSnapshot& snapshot, const std::vector<ObjectID>& rootIDs)
{
	if (rootIDs.empty())
	{
		Log::Write(LogLevel::Error, "Snapshot", "copy: no objects to copy");
		return std::nullopt;
	}

	// 1) ID에서 객체로, 자식 ID에서 부모 ID로 가는 표를 만든다.
	const ObjectSnapshotMap objectsByID = MapObjectsByID(snapshot);
	std::unordered_map<ObjectID, ObjectID> parentByID;
	for (const GameObjectSnapshot& object : snapshot.objects)
	{
		for (const ObjectID& childObjectID : object.childObjectIDs)
		{
			parentByID.emplace(childObjectID, object.objectID);
		}
	}

	const std::unordered_set<ObjectID> requestedIDs(rootIDs.begin(), rootIDs.end());
	for (const ObjectID& rootID : requestedIDs)
	{
		if (!objectsByID.contains(rootID))
		{
			Log::Write(LogLevel::Error, "Snapshot", std::format("copy: object {} is not in the snapshot", rootID.ToString()));
			return std::nullopt;
		}
	}

	// 2) 조상 중에 요청한 객체가 없는 것만 맨 위 객체다. 나머지는 그 조상의 자손으로 함께 복사된다.
	std::unordered_set<ObjectID> topIDs;
	for (const ObjectID& rootID : requestedIDs)
	{
		bool hasRequestedAncestor = false;
		for (auto parent = parentByID.find(rootID); parent != parentByID.end(); parent = parentByID.find(parent->second))
		{
			if (requestedIDs.contains(parent->second))
			{
				hasRequestedAncestor = true;
				break;
			}
		}
		if (!hasRequestedAncestor) { topIDs.insert(rootID); }
	}

	// 3) 맨 위 객체에서 자식 목록을 따라 내려가며 복사할 ID를 모은다.
	std::unordered_set<ObjectID> copiedIDs;
	std::vector<ObjectID> pending(topIDs.begin(), topIDs.end());
	while (!pending.empty())
	{
		const ObjectID current = pending.back();
		pending.pop_back();
		if (!copiedIDs.insert(current).second) { continue; }

		const auto found = objectsByID.find(current);
		if (found != objectsByID.end())
		{
			const std::vector<ObjectID>& children = found->second->childObjectIDs;
			pending.insert(pending.end(), children.begin(), children.end());
		}
	}

	// 4) snapshot 순서대로 담아 붙여넣을 때 등록 순서가 원본과 같게 한다.
	GameObjectCopy copy;
	copy.objects.reserve(copiedIDs.size());
	copy.roots.reserve(topIDs.size());
	for (const GameObjectSnapshot& object : snapshot.objects)
	{
		if (!copiedIDs.contains(object.objectID)) { continue; }

		copy.objects.push_back(object);
		if (topIDs.contains(object.objectID))
		{
			const auto parent = parentByID.find(object.objectID);
			copy.roots.push_back(GameObjectCopy::Root{ object.objectID, parent != parentByID.end() ? parent->second : ObjectID{} });
		}
	}
	return copy;
}

bool RestoreWorld(const SceneSnapshot& snapshot, World& world)
{
	// 이미 있는 객체는 호출자의 것이므로 건드리지 않고 거절한다.
	if (!world.GetGameObjects().empty())
	{
		Log::Write(LogLevel::Error, "Snapshot", "Restore target world is not empty");
		return false;
	}

	std::vector<GameObject*> created;
	if (RestoreGameObjects(snapshot.objects, world, SnapshotReferenceScope::RestoredObjects, created))
	{
		if (RestoreDefaultCamera(snapshot.defaultCameraObjectID, world))
		{
			// 부모가 없는 객체부터 끝내면 그 자손도 함께 끝난다.
			for (GameObject* object : created)
			{
				if (object->GetParent() == nullptr) { world.FinishSpawning(*object); }
			}
			world.SetFolderPaths(snapshot.folderPaths);
			return true;
		}

		// 객체는 만들었지만 카메라를 정하지 못했으면 만든 객체를 지운다. 기본 카메라는 정해지지 않은 상태다.
		for (GameObject* object : created)
		{
			world.DestroyGameObject(object);
		}
	}

	// 실패하면 빈 World로 되돌린다는 계약을 지키려고 삭제 예정 객체를 바로 처리한다. 처음에 비어 있었으므로 이번에 만든 객체뿐이다.
	world.DestroyPendingGameObjects();
	return false;
}
