#include "Prefab.h"

#include "AssetManager.h"
#include "Component/AnimationComponent.h"
#include "Component/ComponentTypeRegistry.h"
#include "Component/PrefabInstanceComponent.h"
#include "Component/SkinComponent.h"
#include "Component/StaticMeshComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Core/Math/Transform.h"
#include "GLTF/GLTFSceneNode.h"
#include "GameObject.h"
#include "Mesh/Skin.h"
#include "Paths.h"
#include "Scene/SnapshotJson.h"
#include "World.h"

#include "rapidjson/document.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace
{
	// glTF Prefab의 루트 객체를 가리키는 하위 이름이다. '#'로 시작해 파일의 노드 이름과 겹치지 않는다.
	constexpr std::string_view ModelRootSubAssetName = "#root";

	void LogPrefabFileError(std::string_view context, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "Prefab", std::format("{}: {}", context, reason));
	}

	/** component의 name 속성 값을 value로 바꾼다. 없는 속성은 끝에 추가한다. */
	void SetSnapshotField(ComponentSnapshot& component, std::string_view name, ComponentFieldValue value)
	{
		std::vector<std::pair<std::string, ComponentFieldValue>>& fields = component.fields;
		const auto field = std::find_if(fields.begin(), fields.end(), [name](const std::pair<std::string, ComponentFieldValue>& entry) { return entry.first == name; });
		if (field != fields.end())
		{
			field->second = std::move(value);
			return;
		}
		fields.emplace_back(std::string(name), std::move(value));
	}

	/**
	 * object의 TransformComponent 스냅샷에 transform을 저장 속성(position, rotationQuaternion, scale)으로 적는다.
	 * 없는 속성은 끝에 추가한다. TransformComponent가 없으면 false를 반환한다.
	 */
	bool SetSnapshotTransform(GameObjectSnapshot& object, const Transform& transform)
	{
		const auto found = std::find_if(object.components.begin(), object.components.end(), [](const ComponentSnapshot& component) { return component.typeName == "TransformComponent"; });
		if (found == object.components.end())
		{
			return false;
		}

		SetSnapshotField(*found, "position", transform.position);
		SetSnapshotField(*found, "rotationQuaternion", transform.rotation);
		SetSnapshotField(*found, "scale", transform.scale);
		return true;
	}

	/** 인스턴스 ownerID가 직접 소유한 객체 중 원본 ID가 sourceID인 객체의 ID다. "ownerID|sourceID"의 해시다. */
	ObjectID MakeOwnedObjectID(ObjectID ownerID, ObjectID sourceID)
	{
		return ObjectID::CreateFromName(ownerID.ToString() + "|" + sourceID.ToString());
	}

	/**
	 * prefab을 루트 ID instanceID로 놓을 때 객체마다 받는 ID를 원본 ID에서 계산된 ID로 가는 표로 돌려준다.
	 * 루트는 instanceID, prefab이 직접 소유한 객체는 "instanceID|원본 ID", 중첩 인스턴스가 소유한 객체는 "소유 루트의 계산된 ID|소유 원본 안의 ID"의 해시다.
	 * 한 단계 풀어 중첩 인스턴스가 바깥에 직접 놓여도 같은 ID가 나오게 하려고, 객체마다 직접 소유한 인스턴스를 기준으로 계산한다.
	 */
	std::unordered_map<ObjectID, ObjectID> MakeInstanceObjectIDs(const Prefab& prefab, ObjectID instanceID)
	{
		std::unordered_map<ObjectID, ObjectID> ids;
		ids.reserve(prefab.objects.size());

		// 소유 루트의 ID를 먼저 알아야 하므로 소유자를 따라 올라간다. 재귀 깊이는 중첩 깊이다.
		const auto resolve = [&](const auto& self, ObjectID sourceID) -> ObjectID
		{
			const auto found = ids.find(sourceID);
			if (found != ids.end()) { return found->second; }

			ObjectID id;
			const auto owner = prefab.nestedOwners.find(sourceID);
			if (sourceID == prefab.rootObjectID)
			{
				id = instanceID;
			}
			else if (owner != prefab.nestedOwners.end())
			{
				id = MakeOwnedObjectID(self(self, owner->second.ownerID), owner->second.sourceID);
			}
			else
			{
				id = MakeOwnedObjectID(instanceID, sourceID);
			}
			ids.emplace(sourceID, id);
			return id;
		};
		for (const GameObjectSnapshot& object : prefab.objects)
		{
			resolve(resolve, object.objectID);
		}
		return ids;
	}

	/** 인스턴스 하나로 만든 객체 목록과, 원본 ID에서 계산된 ID로 가는 표다. 대상 찾기와 저장 비교가 ID를 다시 계산하지 않고 이 표를 쓴다. */
	struct PrefabInstanceObjects
	{
		// 루트가 맨 앞에 오고 나머지는 원본 순서다. 지운 객체(removedObjects)를 뺀 뒤에도 루트는 남는다.
		std::vector<GameObjectSnapshot> objects;
		// 원본 Prefab의 모든 객체를 담는다. 지운 객체도 남아 있으므로, 인스턴스에 있는지는 objects에서 확인한다.
		std::unordered_map<ObjectID, ObjectID> idBySource;
	};

	/**
	 * 인스턴스 항목이 가리키는 원본 객체(원본 ID와 저장할 때의 이름)를 확인하고, instance에서 같은 객체를 계산된 ID로 찾는다.
	 * 원본에 대상이 없거나, 원본 객체의 지금 이름이 targetName과 다르거나, 인스턴스에 대상이 없으면 경고를 남기고 nullptr를 반환한다.
	 */
	GameObjectSnapshot* FindPrefabTargetObject(PrefabInstanceObjects& instance, const Prefab& prefab, ObjectID targetObjectID, std::string_view targetName, std::string_view entryContext)
	{
		// 1) 원본 Prefab에서 대상을 찾고 이름을 확인한다. 원본 객체의 이름이 저장할 때와 다르면 조용히 다른 객체를 고치지 않고 경고로 드러낸다.
		//    glTF 노드 중 이름에 '|'나 '#'가 든 것은 순서로 원본 ID가 정해져 같은 ID가 다른 노드를 가리킬 수 있다.
		//    이름 없는 노드는 객체 이름이 모두 같아 이 확인으로 드러나지 않는다.
		const auto source = std::find_if(prefab.objects.begin(), prefab.objects.end(), [targetObjectID](const GameObjectSnapshot& object) { return object.objectID == targetObjectID; });
		if (source == prefab.objects.end())
		{
			Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target is not in the prefab, skipped", entryContext));
			return nullptr;
		}
		if (source->name != targetName)
		{
			Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target is now named {}, skipped", entryContext, source->name));
			return nullptr;
		}

		// 2) 인스턴스 안의 같은 객체를 계산된 ID로 찾는다. 지운 객체(removedObjects)면 없다.
		//    1)에서 원본에 있음을 확인했으므로 표에도 있다.
		const ObjectID objectID = instance.idBySource.at(targetObjectID);
		const auto object = std::find_if(instance.objects.begin(), instance.objects.end(), [objectID](const GameObjectSnapshot& candidate) { return candidate.objectID == objectID; });
		if (object == instance.objects.end())
		{
			Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target is not in the instance, skipped", entryContext));
			return nullptr;
		}
		return &*object;
	}

	/**
	 * instance(MakeInstanceObjects 결과)에 overrides를 적용한다. 대상은 FindPrefabTargetObject로 찾는다.
	 * 대상을 찾지 못하거나 대상에 그 컴포넌트가 없으면 경고를 남기고 그 항목만 건너뛴다.
	 */
	void ApplyPrefabOverrides(PrefabInstanceObjects& instance, const Prefab& prefab, const std::vector<PrefabOverrideSnapshot>& overrides, std::string_view context)
	{
		for (const PrefabOverrideSnapshot& entry : overrides)
		{
			const std::string entryContext = std::format("{}: override {}.{} on {}", context, entry.componentType, entry.fieldName, entry.targetName);

			GameObjectSnapshot* object = FindPrefabTargetObject(instance, prefab, entry.targetObjectID, entry.targetName, entryContext);
			if (object == nullptr) { continue; }

			// 그 객체의 컴포넌트에서 속성 값을 바꾼다. 컴포넌트가 없으면(원본에서 지워짐) 건너뛴다.
			const auto component = std::find_if(object->components.begin(), object->components.end(), [&entry](const ComponentSnapshot& candidate) { return candidate.typeName == entry.componentType; });
			if (component == object->components.end())
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target has no {}, skipped", entryContext, entry.componentType));
				continue;
			}
			SetSnapshotField(*component, entry.fieldName, entry.value);
		}
	}

	/**
	 * instance(MakeInstanceObjects 결과)에서 removedObjects의 대상과 그 자손을 빼고, 남는 객체의 자식 목록에서도 지운다.
	 * 원본 Prefab에 대상이 없거나, 원본 객체의 지금 이름이 저장할 때와 다르거나, 대상이 원본 루트이면 경고를 남기고 그 항목만 건너뛴다.
	 */
	void ApplyPrefabRemovedObjects(PrefabInstanceObjects& instance, const Prefab& prefab, const std::vector<PrefabRemovedObjectSnapshot>& removedObjects, std::string_view context)
	{
		std::vector<GameObjectSnapshot>& instanceObjects = instance.objects;
		// 뺄 객체의 계산된 ID다. 모두 모은 뒤 한 번에 지운다.
		std::unordered_set<ObjectID> removedIDs;
		for (const PrefabRemovedObjectSnapshot& entry : removedObjects)
		{
			const std::string entryContext = std::format("{}: removed object {}", context, entry.targetName);

			// 1) 원본에서 대상을 찾고 이름을 확인한다. Override와 같은 이유로, 이름이 다르면 다른 객체를 지우지 않고 경고로 드러낸다.
			const auto source = std::find_if(prefab.objects.begin(), prefab.objects.end(), [&entry](const GameObjectSnapshot& object) { return object.objectID == entry.targetObjectID; });
			if (source == prefab.objects.end())
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target is not in the prefab, skipped", entryContext));
				continue;
			}
			if (source->name != entry.targetName)
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target is now named {}, skipped", entryContext, source->name));
				continue;
			}
			// 루트를 빼면 인스턴스가 남지 않는다. 인스턴스를 없애려면 항목 자체를 지워야 한다.
			if (entry.targetObjectID == prefab.rootObjectID)
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: the prefab root cannot be removed, skipped", entryContext));
				continue;
			}

			// 2) 대상부터 자식을 따라가며 계산된 ID를 모은다. 이미 모은 ID는 다시 따라가지 않는다.
			std::vector<ObjectID> pending{ instance.idBySource.at(entry.targetObjectID) };
			while (!pending.empty())
			{
				const ObjectID current = pending.back();
				pending.pop_back();
				if (!removedIDs.insert(current).second) { continue; }

				const auto object = std::find_if(instanceObjects.begin(), instanceObjects.end(), [current](const GameObjectSnapshot& candidate) { return candidate.objectID == current; });
				if (object != instanceObjects.end())
				{
					pending.insert(pending.end(), object->childObjectIDs.begin(), object->childObjectIDs.end());
				}
			}
		}
		if (removedIDs.empty()) { return; }

		// 3) 남는 객체의 자식 목록에서 지운 뒤 객체를 뺀다. 자식 목록에 없는 객체가 남으면 복원이 실패하기 때문이다.
		for (GameObjectSnapshot& object : instanceObjects)
		{
			std::erase_if(object.childObjectIDs, [&removedIDs](ObjectID child) { return removedIDs.contains(child); });
		}
		std::erase_if(instanceObjects, [&removedIDs](const GameObjectSnapshot& object) { return removedIDs.contains(object.objectID); });
	}

	/**
	 * instance(MakeInstanceObjects 결과)에서 removedComponents의 대상 객체가 가진 그 타입의 컴포넌트를 뺀다. 대상은 FindPrefabTargetObject로 찾는다.
	 * 대상을 찾지 못하거나, 대상에 그 컴포넌트가 없거나(원본에서 지워짐), 인스턴스 루트의 TransformComponent 또는 PrefabInstanceComponent이면 경고를 남기고 그 항목만 건너뛴다.
	 */
	void ApplyPrefabRemovedComponents(PrefabInstanceObjects& instance, const Prefab& prefab, const std::vector<PrefabRemovedComponentSnapshot>& removedComponents, std::string_view context)
	{
		for (const PrefabRemovedComponentSnapshot& entry : removedComponents)
		{
			const std::string entryContext = std::format("{}: removed component {} on {}", context, entry.componentType, entry.targetName);

			// Transform은 GameObject가 항상 가지고, 루트 표시는 Level 저장이 인스턴스를 알아보는 데 쓰므로 빼지 않는다.
			if (entry.componentType == "TransformComponent" || entry.componentType == "PrefabInstanceComponent")
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: this component cannot be removed, skipped", entryContext));
				continue;
			}

			GameObjectSnapshot* object = FindPrefabTargetObject(instance, prefab, entry.targetObjectID, entry.targetName, entryContext);
			if (object == nullptr) { continue; }

			const auto component = std::find_if(object->components.begin(), object->components.end(), [&entry](const ComponentSnapshot& candidate) { return candidate.typeName == entry.componentType; });
			if (component == object->components.end())
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target has no {}, skipped", entryContext, entry.componentType));
				continue;
			}
			object->components.erase(component);
		}
	}

	/**
	 * instance(MakeInstanceObjects 결과)에 addedComponents를 대상 객체의 컴포넌트 끝에 붙인다. 대상은 FindPrefabTargetObject로 찾는다.
	 * 대상을 찾지 못하거나, 대상에 함께 붙일 수 없는 타입(ComponentTypeRegistry::AreTypesRelated)이 이미 있으면(원본에 나중에 생긴 경우) 경고를 남기고 그 항목만 건너뛴다.
	 */
	void ApplyPrefabAddedComponents(PrefabInstanceObjects& instance, const Prefab& prefab, const std::vector<PrefabAddedComponentSnapshot>& addedComponents, std::string_view context)
	{
		const ComponentTypeRegistry& registry = ComponentTypeRegistry::Get();
		for (const PrefabAddedComponentSnapshot& entry : addedComponents)
		{
			const std::string entryContext = std::format("{}: added component {} on {}", context, entry.component.typeName, entry.targetName);

			GameObjectSnapshot* object = FindPrefabTargetObject(instance, prefab, entry.targetObjectID, entry.targetName, entryContext);
			if (object == nullptr) { continue; }

			// 파일에서 읽을 때 등록부 이름을 확인했지만, 코드에서 만든 스냅샷도 받으므로 다시 찾는다.
			const ComponentTypeInfo* addedType = registry.FindByName(entry.component.typeName);
			if (addedType == nullptr)
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: unknown component type, skipped", entryContext));
				continue;
			}
			const auto related = std::find_if(object->components.begin(), object->components.end(), [&registry, addedType](const ComponentSnapshot& component)
			{
				const ComponentTypeInfo* existing = registry.FindByName(component.typeName);
				return existing != nullptr && ComponentTypeRegistry::AreTypesRelated(*existing, *addedType);
			});
			if (related != object->components.end())
			{
				Log::Write(LogLevel::Warning, "Prefab", std::format("{}: target already has {}, skipped", entryContext, related->typeName));
				continue;
			}
			object->components.push_back(entry.component);
		}
	}

	/** object에서 typeName 컴포넌트의 스냅샷을 찾는다. 없으면 nullptr다. */
	const ComponentSnapshot* FindComponentSnapshot(const GameObjectSnapshot& object, std::string_view typeName)
	{
		const auto found = std::find_if(object.components.begin(), object.components.end(), [typeName](const ComponentSnapshot& component) { return component.typeName == typeName; });
		return found != object.components.end() ? &*found : nullptr;
	}

	/** component에서 name 속성 값이 T이면 그 주소를, 속성이 없거나 종류가 다르면 nullptr를 반환한다. */
	template <typename T>
	const T* FindFieldValue(const ComponentSnapshot& component, std::string_view name)
	{
		for (const auto& [fieldName, value] : component.fields)
		{
			if (fieldName == name)
			{
				return std::get_if<T>(&value);
			}
		}
		return nullptr;
	}

	/** object의 TransformComponent 스냅샷에서 저장 속성(position, rotationQuaternion, scale)을 읽는다. 하나라도 없으면 nullopt다. */
	std::optional<Transform> GetSnapshotTransform(const GameObjectSnapshot& object)
	{
		const ComponentSnapshot* component = FindComponentSnapshot(object, "TransformComponent");
		if (component == nullptr) { return std::nullopt; }

		const Vector3* position = FindFieldValue<Vector3>(*component, "position");
		const Quaternion* rotation = FindFieldValue<Quaternion>(*component, "rotationQuaternion");
		const Vector3* scale = FindFieldValue<Vector3>(*component, "scale");
		if (position == nullptr || rotation == nullptr || scale == nullptr) { return std::nullopt; }

		Transform transform;
		transform.position = *position;
		transform.rotation = *rotation;
		transform.scale = *scale;
		return transform;
	}

	/**
	 * prefab의 사본을 인스턴스 하나의 객체 목록으로 만든다. ID는 MakeInstanceObjectIDs로 계산하며 루트는 instanceID를 받는다.
	 * 루트가 맨 앞에 오고 나머지는 원본 순서다. prefab.path가 있으면 루트에 그 경로의 PrefabInstanceComponent를 붙인다(이미 있으면 경로만 바꾼다).
	 * 원본 루트가 목록에 없으면 nullopt를 반환한다.
	 */
	std::optional<PrefabInstanceObjects> MakeInstanceObjects(const Prefab& prefab, ObjectID instanceID)
	{
		// 1) 원본은 캐시에 남겨 두고 사본을 고친다. 같은 Prefab을 여러 번 놓을 수 있어야 하기 때문이다.
		std::vector<GameObjectSnapshot> inner = prefab.objects;

		// 2) 사본의 ID를 바꾼다. 인스턴스마다 instanceID가 달라 겹치지 않고, 같은 instanceID면 늘 같은 ID가 나와 저장할 때 다시 알아볼 수 있다.
		std::unordered_map<ObjectID, ObjectID> idBySource = MakeInstanceObjectIDs(prefab, instanceID);
		ReplaceObjectIDs(inner, idBySource);

		const auto root = std::find_if(inner.begin(), inner.end(), [instanceID](const GameObjectSnapshot& object) { return object.objectID == instanceID; });
		if (root == inner.end()) { return std::nullopt; }

		// 3) 루트에 인스턴스 표시를 붙인다. Prefab 루트가 이미 다른 Prefab의 인스턴스이면 같은 타입이 있으므로 경로만 바꾼다.
		if (!prefab.path.empty())
		{
			std::vector<ComponentSnapshot>& components = root->components;
			const auto marker = std::find_if(components.begin(), components.end(), [](const ComponentSnapshot& component) { return component.typeName == "PrefabInstanceComponent"; });
			ComponentSnapshot newMarker{ "PrefabInstanceComponent", { { "prefabPath", ComponentFieldValue(prefab.path) } } };
			if (marker != components.end())
			{
				*marker = std::move(newMarker);
			}
			else
			{
				components.push_back(std::move(newMarker));
			}
		}

		// 4) 루트를 맨 앞에 두고 나머지는 원본 순서를 지킨다.
		std::rotate(inner.begin(), root, root + 1);
		return PrefabInstanceObjects{ std::move(inner), std::move(idBySource) };
	}

	/** 인스턴스 하나를 원본대로 다시 만든 기대 객체와, 계산된 ID에서 원본 객체로 가는 표다. 저장할 때 지금 객체와 비교하는 데 쓴다. */
	struct ExpectedPrefabInstance
	{
		// MakeInstanceObjects 결과다. 펼치기와 같은 함수로 만들어 참조 속성 안의 ID도 계산된 ID로 바뀌어 있다.
		PrefabInstanceObjects instance;
		// 원본 객체는 prefab.objects(캐시가 소유)를 가리킨다. Override에는 계산된 ID가 아니라 원본 ID와 원본 이름을 적는다.
		std::unordered_map<ObjectID, const GameObjectSnapshot*> sourceByID;
	};

	/** 루트가 rootID인 인스턴스의 기대 객체를 만든다. 원본 루트가 원본 목록에 없으면 nullopt를 반환한다. 결과는 prefab보다 오래 쓰지 않는다. */
	std::optional<ExpectedPrefabInstance> MakeExpectedPrefabInstance(const Prefab& prefab, ObjectID rootID)
	{
		std::optional<PrefabInstanceObjects> instance = MakeInstanceObjects(prefab, rootID);
		if (!instance.has_value()) { return std::nullopt; }

		ExpectedPrefabInstance expected{ std::move(*instance), {} };
		for (const GameObjectSnapshot& source : prefab.objects)
		{
			expected.sourceByID.emplace(expected.instance.idBySource.at(source.objectID), &source);
		}
		return expected;
	}

	/**
	 * 루트가 rootID인 인스턴스의 지금 객체(objects)를 기대 객체와 속성마다 비교해, 다른 값을 Override로 돌려준다.
	 * 지금 객체나 컴포넌트나 속성이 없으면(지운 경우) 비교하지 않는다. 루트의 TransformComponent(배치)와 PrefabInstanceComponent(표시)는 비교하지 않는다.
	 * 기대 객체에 없는 컴포넌트(추가한 컴포넌트)는 CollectPrefabAddedComponents가 전체 값으로 담으므로 여기서 보지 않는다.
	 */
	std::vector<PrefabOverrideSnapshot> CollectPrefabOverrides(const std::vector<GameObjectSnapshot>& objects, const std::unordered_map<ObjectID, std::size_t>& indexByID, const ExpectedPrefabInstance& expected, ObjectID rootID)
	{
		std::vector<PrefabOverrideSnapshot> overrides;
		for (const GameObjectSnapshot& expectedObject : expected.instance.objects)
		{
			const auto current = indexByID.find(expectedObject.objectID);
			const auto source = expected.sourceByID.find(expectedObject.objectID);
			if (current == indexByID.end() || source == expected.sourceByID.end()) { continue; }

			const GameObjectSnapshot& currentObject = objects[current->second];
			const bool isRoot = expectedObject.objectID == rootID;
			for (const ComponentSnapshot& expectedComponent : expectedObject.components)
			{
				if (isRoot && (expectedComponent.typeName == "TransformComponent" || expectedComponent.typeName == "PrefabInstanceComponent")) { continue; }

				const ComponentSnapshot* currentComponent = FindComponentSnapshot(currentObject, expectedComponent.typeName);
				if (currentComponent == nullptr) { continue; }

				for (const auto& [fieldName, expectedValue] : expectedComponent.fields)
				{
					const auto currentField = std::find_if(currentComponent->fields.begin(), currentComponent->fields.end(), [&fieldName](const std::pair<std::string, ComponentFieldValue>& entry) { return entry.first == fieldName; });
					if (currentField == currentComponent->fields.end() || AreFieldValuesEqual(expectedValue, currentField->second)) { continue; }

					overrides.push_back(PrefabOverrideSnapshot{ source->second->objectID, source->second->name, expectedComponent.typeName, fieldName, currentField->second });
				}
			}
		}
		return overrides;
	}

	/**
	 * 기대 객체에는 있는데 지금 객체(objects)에는 없는 타입의 컴포넌트를 찾는다. 지금 객체가 없으면(객체째 지운 경우, removedObjects가 맡음) 보지 않는다.
	 * 결과는 기대 객체 순서, 객체 안에서는 원본 컴포넌트 순서다. 타입은 이름으로 비교한다(객체당 같은 타입은 하나).
	 */
	std::vector<PrefabRemovedComponentSnapshot> CollectPrefabRemovedComponents(const std::vector<GameObjectSnapshot>& objects, const std::unordered_map<ObjectID, std::size_t>& indexByID, const ExpectedPrefabInstance& expected)
	{
		std::vector<PrefabRemovedComponentSnapshot> removedComponents;
		for (const GameObjectSnapshot& expectedObject : expected.instance.objects)
		{
			const auto current = indexByID.find(expectedObject.objectID);
			const auto source = expected.sourceByID.find(expectedObject.objectID);
			if (current == indexByID.end() || source == expected.sourceByID.end()) { continue; }

			for (const ComponentSnapshot& expectedComponent : expectedObject.components)
			{
				if (FindComponentSnapshot(objects[current->second], expectedComponent.typeName) != nullptr) { continue; }

				removedComponents.push_back(PrefabRemovedComponentSnapshot{ source->second->objectID, source->second->name, expectedComponent.typeName });
			}
		}
		return removedComponents;
	}

	/**
	 * 지금 객체(objects)에서 기대 객체에 없는 타입의 컴포넌트를 찾아 전체 값으로 돌려준다. 지금 객체가 없으면(지운 경우) 보지 않는다.
	 * 결과는 기대 객체 순서(루트 먼저, 나머지는 원본 순서), 객체 안에서는 붙은 순서다. 타입은 이름으로 비교한다(객체당 같은 타입은 하나).
	 */
	std::vector<PrefabAddedComponentSnapshot> CollectPrefabAddedComponents(const std::vector<GameObjectSnapshot>& objects, const std::unordered_map<ObjectID, std::size_t>& indexByID, const ExpectedPrefabInstance& expected)
	{
		std::vector<PrefabAddedComponentSnapshot> addedComponents;
		for (const GameObjectSnapshot& expectedObject : expected.instance.objects)
		{
			const auto current = indexByID.find(expectedObject.objectID);
			const auto source = expected.sourceByID.find(expectedObject.objectID);
			if (current == indexByID.end() || source == expected.sourceByID.end()) { continue; }

			// 루트의 TransformComponent와 PrefabInstanceComponent는 기대 객체에도 있어 여기서 걸러진다.
			for (const ComponentSnapshot& currentComponent : objects[current->second].components)
			{
				if (FindComponentSnapshot(expectedObject, currentComponent.typeName) != nullptr) { continue; }

				addedComponents.push_back(PrefabAddedComponentSnapshot{ source->second->objectID, source->second->name, currentComponent });
			}
		}
		return addedComponents;
	}

	/**
	 * expected 인스턴스에서, 원본 Prefab에는 있는데 지금 객체(indexByID)에는 없는 안쪽 객체를 찾는다.
	 * 부모가 남아 있는 맨 위 객체만 원본 순서로 돌려준다. 자손은 펼칠 때 함께 빠지기 때문이다.
	 */
	std::vector<PrefabRemovedObjectSnapshot> CollectPrefabRemovedObjects(const std::unordered_map<ObjectID, std::size_t>& indexByID, const Prefab& prefab, const ExpectedPrefabInstance& expected)
	{
		// 원본 ID에서 원본 부모 ID로 가는 표다. 지운 객체 중 맨 위인지 판단하는 데 쓴다.
		std::unordered_map<ObjectID, ObjectID> parentByID;
		for (const GameObjectSnapshot& source : prefab.objects)
		{
			for (ObjectID child : source.childObjectIDs)
			{
				parentByID.emplace(child, source.objectID);
			}
		}

		// 원본 객체가 지금 있는지 계산된 ID로 확인한다. 원본 루트는 항상 있다(루트를 지우면 인스턴스 항목 자체가 없다).
		const auto isPresent = [&](ObjectID sourceID)
		{
			if (sourceID == prefab.rootObjectID) { return true; }
			return indexByID.contains(expected.instance.idBySource.at(sourceID));
		};

		std::vector<PrefabRemovedObjectSnapshot> removedObjects;
		for (const GameObjectSnapshot& source : prefab.objects)
		{
			if (isPresent(source.objectID)) { continue; }

			// 부모도 없으면 부모 항목이 이 객체까지 빼므로 적지 않는다.
			const auto parent = parentByID.find(source.objectID);
			if (parent != parentByID.end() && !isPresent(parent->second)) { continue; }

			removedObjects.push_back(PrefabRemovedObjectSnapshot{ source.objectID, source.name });
		}
		return removedObjects;
	}

	/** InstantiatePrefab과 같지만 시작하지 않는다. 성공하면 호출자가 반환된 루트로 World::FinishSpawning을 부른다. */
	GameObject* InstantiatePrefabUnfinished(World& world, const Prefab& prefab, const PrefabPlacement& placement)
	{
		// 1) 루트 ID만 무작위로 뽑고 안쪽은 계산식으로 정한다. Level을 불러올 때와 같은 규칙이라 저장할 때 다시 알아볼 수 있다.
		const ObjectID rootID = ObjectID::Generate();
		std::optional<PrefabInstanceObjects> instance = MakeInstanceObjects(prefab, rootID);
		if (!instance.has_value())
		{
			Log::Write(LogLevel::Error, "Prefab", "prefab root is not in its objects");
			return nullptr;
		}

		// 2) 복원한다. 실패하면 RestoreGameObjects가 이번에 만든 객체만 삭제 예정으로 표시한다.
		std::vector<GameObject*> created;
		if (!RestoreGameObjects(instance->objects, world, SnapshotReferenceScope::RestoredObjects, created)) { return nullptr; }

		// 3) 루트에 배치 값을 적용한다. 루트는 부모가 없으므로 로컬 Transform이 곧 월드 Transform이다.
		GameObject* root = world.FindGameObject(rootID);
		if (placement.name.has_value())
		{
			root->SetName(*placement.name);
		}
		if (placement.transform.has_value())
		{
			root->GetComponent<TransformComponent>()->SetTransform(*placement.transform);
		}
		return root;
	}
}

GameObject* InstantiatePrefab(World& world, const Prefab& prefab, const PrefabPlacement& placement)
{
	GameObject* root = InstantiatePrefabUnfinished(world, prefab, placement);
	// 이름과 위치를 넣은 뒤에 시작해 BeginPlay가 배치된 값을 보게 한다.
	if (root != nullptr) { world.FinishSpawning(*root); }
	return root;
}

GameObject* InstantiateModel(World& world, const std::shared_ptr<const Model>& model, const std::vector<std::shared_ptr<const Material>>& materialOverrides, const PrefabPlacement& placement)
{
	if (model == nullptr)
	{
		Log::Write(LogLevel::Error, "Prefab", "InstantiateModel needs a model");
		return nullptr;
	}
	if (!materialOverrides.empty() && materialOverrides.size() != model->meshes.size())
	{
		Log::Write(LogLevel::Error, "Prefab", std::format("{}: material overrides must be empty or match the {} meshes", model->GetPath(), model->meshes.size()));
		return nullptr;
	}

	// 같은 모델의 Prefab은 캐시되므로 여러 번 놓아도 임시 World는 처음 한 번만 만든다. 실패 이유는 LoadPrefab이 로그로 남긴다.
	const std::shared_ptr<const Prefab> prefab = AssetManager::Get().LoadPrefab(model->GetPath());
	if (prefab == nullptr) { return nullptr; }
	GameObject* root = InstantiatePrefabUnfinished(world, *prefab, placement);
	if (root == nullptr) { return nullptr; }

	if (!materialOverrides.empty())
	{
		// 놓은 계층을 돌며 메시 컴포넌트가 가진 메시가 모델의 몇 번 메시인지 찾아 그 번호의 재질로 바꾼다. nullptr 칸은 기본 재질 그대로 둔다.
		std::vector<GameObject*> pending{ root };
		while (!pending.empty())
		{
			GameObject* object = pending.back();
			pending.pop_back();
			StaticMeshComponent* meshComponent = object->GetComponent<StaticMeshComponent>();
			if (meshComponent != nullptr)
			{
				const auto found = std::find(model->meshes.begin(), model->meshes.end(), meshComponent->GetStaticMesh());
				if (found != model->meshes.end())
				{
					const std::shared_ptr<const Material>& material = materialOverrides[static_cast<std::size_t>(found - model->meshes.begin())];
					if (material != nullptr && !meshComponent->SetMaterial(material))
					{
						Log::Write(LogLevel::Error, "Prefab", std::format("{}: could not set the override material on {}", model->GetPath(), object->GetName()));
						// 시작하지 않은 채 삭제 예정이 된다.
						world.DestroyGameObject(root);
						return nullptr;
					}
				}
			}
			pending.insert(pending.end(), object->GetChildren().begin(), object->GetChildren().end());
		}
	}

	// 재질까지 바꾼 뒤에 시작해 BeginPlay가 바뀐 재질을 보게 한다.
	world.FinishSpawning(*root);
	return root;
}

bool BuildModelHierarchy(GameObject& root, const std::shared_ptr<const Model>& modelAsset, const std::vector<std::shared_ptr<const Material>>& materialOverrides, std::vector<GameObject*>& outNodeObjects)
{
	if (modelAsset == nullptr) { return false; }

	World& world = root.GetWorld();
	const Model& model = *modelAsset;

	// 뼈 노드는 GameObject가 아니라 포즈 배열의 칸으로 다룬다. 뼈 아래의 노드도 연결할 부모 GameObject가 없어 만들지 않는다.
	std::vector<bool> isJoint(model.sceneNodes.size(), false);
	for (const std::shared_ptr<const Skin>& skin : model.skins)
	{
		for (const std::size_t joint : skin->joints)
		{
			isJoint[joint] = true;
		}
	}

	std::vector<bool> skipsObject(model.sceneNodes.size(), false);
	std::size_t skippedNonJointCount = 0;
	for (std::size_t i = 0; i < model.sceneNodes.size(); ++i)
	{
		// 자신이나 조상 중에 뼈가 있으면 만들지 않는다.
		std::optional<std::size_t> current = i;
		while (current.has_value() && !isJoint[*current])
		{
			current = model.sceneNodes[*current].parent;
		}
		skipsObject[i] = current.has_value();
		if (skipsObject[i] && !isJoint[i])
		{
			++skippedNonJointCount;
		}
	}
	if (skippedNonJointCount > 0)
	{
		Log::Write(LogLevel::Warning, "Level", std::format("{} nodes under skin joints are not created as GameObjects", skippedNonJointCount));
	}

	std::vector<GameObject*> nodeObjects;
	nodeObjects.reserve(model.sceneNodes.size());

	for (std::size_t i = 0; i < model.sceneNodes.size(); ++i)
	{
		const GLTFSceneNode& sceneNode = model.sceneNodes[i];
		if (skipsObject[i])
		{
			// 노드 번호와 칸 번호를 맞추려고 GameObject가 없는 칸도 남긴다.
			nodeObjects.push_back(nullptr);
			continue;
		}

		std::unique_ptr<GameObject> newNodeObject = std::make_unique<GameObject>(world);
		// glTF 노드 이름을 객체 이름으로 쓴다. 이름 없는 노드는 기본 이름("GameObject")을 둔다. Override를 적용할 때 원본 객체를 이름으로 확인한다.
		if (!sceneNode.name.empty())
		{
			newNodeObject->SetName(sceneNode.name);
		}
		newNodeObject->GetComponent<TransformComponent>()->SetTransform(sceneNode.localTransform);

		if (sceneNode.mesh.has_value())
		{
			const std::size_t meshIndex = *sceneNode.mesh;
			std::unique_ptr<StaticMeshComponent> mesh = std::make_unique<StaticMeshComponent>();
			mesh->SetStaticMesh(model.meshes[meshIndex]);

			// 덮어쓸 재질이 있을 때만 지정한다. 없으면 메시의 재질로 그리므로, 나중에 메시를 바꾸면 재질도 따라 바뀐다.
			if (!materialOverrides.empty() && materialOverrides[meshIndex] != nullptr)
			{
				mesh->SetMaterial(materialOverrides[meshIndex]);
			}
			newNodeObject->AddComponent(std::move(mesh));
		}

		GameObject* nodeObject = world.AddGameObject(std::move(newNodeObject));
		if (nodeObject == nullptr)
		{
			// 아직 루트 아래에 연결하기 전이라 루트 삭제로 함께 지워지지 않는다.
			for (GameObject* createdObject : nodeObjects)
			{
				if (createdObject != nullptr)
				{
					world.DestroyGameObject(createdObject);
				}
			}
			return false;
		}
		nodeObjects.push_back(nodeObject);
	}

	// SetParent는 월드에 등록된 객체끼리만 연결할 수 있다.
	for (std::size_t i = 0; i < model.sceneNodes.size(); ++i)
	{
		// GameObject를 만든 노드의 부모 노드에는 항상 GameObject가 있다. 부모가 뼈였다면 이 노드도 건너뛰었다.
		if (nodeObjects[i] == nullptr) { continue; }

		const std::optional<std::size_t>& parentIndex = model.sceneNodes[i].parent;
		GameObject* parent = parentIndex.has_value() ? nodeObjects[*parentIndex] : &root;
		nodeObjects[i]->SetParent(parent);
	}

	// 클립이 있으면 재생 컴포넌트를 붙이고 노드 연결까지만 한다. 무엇을 재생할지는 게임 코드가 Play로 정한다.
	// 스킨 연결이 포즈를 읽도록 주소를 남긴다. 클립이 없으면 nullptr이며 스킨은 원래 값을 쓴다.
	const AnimationComponent* animation = nullptr;
	if (!model.animations.empty())
	{
		std::vector<TransformComponent*> nodeTransforms;
		nodeTransforms.reserve(nodeObjects.size());
		for (GameObject* nodeObject : nodeObjects)
		{
			// GameObject가 없는 노드(뼈)는 nullptr로 둔다. 재생 컴포넌트는 그 노드 값을 포즈에만 적는다.
			nodeTransforms.push_back(nodeObject != nullptr ? nodeObject->GetComponent<TransformComponent>() : nullptr);
		}

		// 원래 자세는 SetModel이 모델 배치표에서 채운다. SetModel이 노드 연결을 비우므로 연결은 그 뒤에 넣는다.
		std::unique_ptr<AnimationComponent> animationComponent = std::make_unique<AnimationComponent>();
		animationComponent->SetModel(modelAsset);
		// 목록을 모델 노드 수로 만들었으므로 성공해야 한다. 실패하면 호출자가 루트와 함께 만든 노드를 지운다.
		if (!animationComponent->SetNodeTransforms(std::move(nodeTransforms)))
		{
			Log::Write(LogLevel::Error, "Level", std::format("{}: animation node list does not match the model", root.GetName()));
			return false;
		}
		animation = animationComponent.get();
		root.AddComponent(std::move(animationComponent));
	}

	// 스킨이 붙은 메시 노드의 GameObject에 스킨 연결을 붙인다.
	for (std::size_t i = 0; i < model.sceneNodes.size(); ++i)
	{
		if (nodeObjects[i] == nullptr || !model.sceneNodes[i].skin.has_value()) { continue; }

		std::unique_ptr<SkinComponent> skin = std::make_unique<SkinComponent>();
		skin->SetSkin(modelAsset, i, animation);
		nodeObjects[i]->AddComponent(std::move(skin));
	}

	// 호출자가 노드 번호로 객체를 찾을 수 있게 넘긴다.
	outNodeObjects = std::move(nodeObjects);
	return true;
}

std::optional<Prefab> CreatePrefabFromWorld(const World& world, const GameObject& root)
{
	// CaptureWorld가 실패 원인을 로그로 남긴다.
	std::optional<SceneSnapshot> snapshot = CaptureWorld(world);
	if (!snapshot.has_value()) { return std::nullopt; }
	// 폴더는 레벨의 Hierarchy 정리용이라 Prefab에는 담지 않는다.
	for (GameObjectSnapshot& object : snapshot->objects) { object.folderPath.clear(); }
	return Prefab{ std::move(snapshot->objects), root.GetObjectID() };
}

std::optional<Prefab> CreateModelPrefab(const std::shared_ptr<const Model>& model, const std::vector<std::shared_ptr<const Material>>& materialOverrides)
{
	if (model == nullptr)
	{
		Log::Write(LogLevel::Error, "Prefab", "cannot create a prefab without a model");
		return std::nullopt;
	}
	// BuildModelHierarchy가 메시 번호로 바로 꺼내므로 길이를 먼저 확인한다.
	if (!materialOverrides.empty() && materialOverrides.size() != model->meshes.size())
	{
		Log::Write(LogLevel::Error, "Prefab", std::format("{}: material override count does not match mesh count", model->GetName()));
		return std::nullopt;
	}

	// 객체를 만들어 찍기만 하는 World다. 그리지 않으며 함수가 끝나면 객체와 함께 사라진다.
	World builder;
	GameObject* root = builder.CreateGameObject(model->GetName(), Transform{});
	std::vector<GameObject*> nodeObjects;
	if (root == nullptr || !BuildModelHierarchy(*root, model, materialOverrides, nodeObjects))
	{
		Log::Write(LogLevel::Error, "Prefab", std::format("{}: could not build the model hierarchy", model->GetName()));
		return std::nullopt;
	}

	std::optional<Prefab> prefab = CreatePrefabFromWorld(builder, *root);
	if (!prefab.has_value()) { return std::nullopt; }

	// 임시 World가 뽑은 무작위 ID를 모델 경로와 노드의 하위 이름으로 정한 원본 ID로 바꾼다.
	// 불러올 때마다 같은 원본 ID가 나와야 인스턴스와 Override가 Prefab 안 객체를 가리킬 수 있다.
	// 경로는 대소문자를 맞춘 키를 써서, 같은 모델을 다른 대소문자로 적어도 같은 ID가 나오게 한다.
	const std::string modelKey = Paths::MakeAssetKey(model->GetPath());
	std::unordered_map<ObjectID, ObjectID> sourceIDs;
	sourceIDs.emplace(root->GetObjectID(), ObjectID::CreateFromName(Paths::MakeSubAssetPath(modelKey, ModelRootSubAssetName)));
	for (std::size_t i = 0; i < nodeObjects.size(); ++i)
	{
		if (nodeObjects[i] != nullptr)
		{
			sourceIDs.emplace(nodeObjects[i]->GetObjectID(), ObjectID::CreateFromName(Paths::MakeSubAssetPath(modelKey, model->sceneNodes[i].subAssetName)));
		}
	}

	// 해시를 계산하지 못하면 무효 ID가 나온다. 무효 ID로는 객체를 등록할 수 없어 실패시킨다.
	const bool hasInvalidID = std::any_of(sourceIDs.begin(), sourceIDs.end(), [](const std::pair<const ObjectID, ObjectID>& pair) { return !pair.second.IsValid(); });
	if (hasInvalidID)
	{
		Log::Write(LogLevel::Error, "Prefab", std::format("{}: could not create source object IDs", model->GetName()));
		return std::nullopt;
	}

	ReplaceObjectIDs(prefab->objects, sourceIDs);
	prefab->rootObjectID = sourceIDs.at(root->GetObjectID());
	return prefab;
}

bool SavePrefabFile(const std::filesystem::path& path, const Prefab& prefab, AssetManager& assets)
{
	const std::string context = PathToText(path);

	// JSON 트리를 먼저 모두 만든다. 에셋 참조를 저장할 수 없으면 파일을 건드리기 전에 실패한다.
	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Document::AllocatorType& allocator = document.GetAllocator();
	const std::string rootText = prefab.rootObjectID.ToString();
	document.AddMember("rootObject", rapidjson::Value(rootText.c_str(), static_cast<rapidjson::SizeType>(rootText.size()), allocator), allocator);
	rapidjson::Value objects;
	if (!WriteGameObjects(prefab.objects, assets, allocator, objects, context)) { return false; }
	document.AddMember("objects", objects, allocator);

	return WriteJsonFile(path, document, context);
}

std::optional<Prefab> LoadPrefabFile(const std::filesystem::path& path, AssetManager& assets)
{
	const std::string context = PathToText(path);
	rapidjson::Document document;
	if (!ReadJsonFile(path, document, context)) { return std::nullopt; }

	// 맨 위는 rootObject와 objects 두 항목만 있어야 한다. 항목이 둘이고 둘 다 찾으면 다른 이름은 끼어 있을 수 없다.
	// 형식 번호는 두지 않는다. 구조가 바뀌면 옛 파일은 이 검사들로 실패하고, 파일을 한꺼번에 다시 저장해 맞춘다.
	if (!document.IsObject() || document.MemberCount() != 2)
	{
		LogPrefabFileError(context, "top level must be an object with only rootObject and objects");
		return std::nullopt;
	}
	const auto rootJson = document.FindMember("rootObject");
	const auto objectsJson = document.FindMember("objects");
	if (rootJson == document.MemberEnd() || objectsJson == document.MemberEnd())
	{
		LogPrefabFileError(context, "top level must have rootObject and objects");
		return std::nullopt;
	}

	const std::optional<ObjectID> rootObjectID = rootJson->value.IsString() ? ObjectID::Parse(std::string_view(rootJson->value.GetString(), rootJson->value.GetStringLength())) : std::nullopt;
	if (!rootObjectID.has_value())
	{
		LogPrefabFileError(context, "rootObject must be a valid ObjectID string");
		return std::nullopt;
	}

	std::optional<std::vector<GameObjectSnapshot>> objects = ReadGameObjects(objectsJson->value, assets, context);
	if (!objects.has_value()) { return std::nullopt; }

	// 루트는 목록 안에 있어야 하고 누구의 자식도 아니어야 한다. 놓을 때 루트의 로컬 Transform을 월드 Transform으로 쓰기 때문이다.
	// ID 중복은 ReadGameObjects가, 목록 밖을 가리키는 자식이나 참조는 놓을 때 복원이 거절한다.
	const bool hasRoot = std::any_of(objects->begin(), objects->end(), [&rootObjectID](const GameObjectSnapshot& object) { return object.objectID == *rootObjectID; });
	if (!hasRoot)
	{
		LogPrefabFileError(context, "rootObject is not in objects");
		return std::nullopt;
	}
	for (const GameObjectSnapshot& object : *objects)
	{
		const bool isParentOfRoot = std::find(object.childObjectIDs.begin(), object.childObjectIDs.end(), *rootObjectID) != object.childObjectIDs.end();
		if (isParentOfRoot)
		{
			LogPrefabFileError(context, std::format("rootObject is a child of {}", object.name));
			return std::nullopt;
		}
	}

	return Prefab{ std::move(*objects), *rootObjectID };
}

bool ExpandPrefabInstances(std::vector<GameObjectSnapshot>& objects, std::unordered_map<ObjectID, PrefabObjectOwner>* outNestedOwners, AssetManager& assets, std::string_view context)
{
	std::vector<GameObjectSnapshot> expanded;
	expanded.reserve(objects.size());
	for (GameObjectSnapshot& entry : objects)
	{
		if (!entry.prefabInstance.has_value())
		{
			expanded.push_back(std::move(entry));
			continue;
		}

		const std::string entryContext = std::format("{}: instance {} ({})", context, entry.name, entry.prefabInstance->prefabPath);

		// 1) 원본을 불러온다. 캐시된 원본은 이미 펼쳐져 있고 중첩 소유 정보(nestedOwners)도 담고 있으므로 중첩 인스턴스도 이 한 번으로 끝난다.
		//    순환 참조는 LoadPrefab이 찾아 실패한다.
		const std::shared_ptr<const Prefab> prefab = assets.LoadPrefab(entry.prefabInstance->prefabPath);
		if (prefab == nullptr)
		{
			LogPrefabFileError(entryContext, "could not load the prefab");
			return false;
		}

		// 2) 인스턴스 객체 목록을 만든다. 루트는 항목 ID를 받아 맨 앞에 오고, 루트에 인스턴스 표시가 붙는다.
		std::optional<PrefabInstanceObjects> inner = MakeInstanceObjects(*prefab, entry.objectID);
		if (!inner.has_value())
		{
			LogPrefabFileError(entryContext, "prefab root is not in its objects");
			return false;
		}

		// 3) 원본과 다르게 저장한 값을 넣는다. 배치보다 먼저 넣어 루트 Transform은 항상 항목의 transform이 정하게 한다.
		ApplyPrefabOverrides(*inner, *prefab, entry.prefabInstance->overrides, entryContext);
		// 지운 원본 객체와 그 자손을 뺀다. 루트는 빼지 않으므로 아래 inner->objects.front()는 여전히 루트다.
		ApplyPrefabRemovedObjects(*inner, *prefab, entry.prefabInstance->removedObjects, entryContext);
		// 뗀 원본 컴포넌트를 빼고 원본에 없던 컴포넌트를 붙인다. 객체를 뺀 뒤에 해서, 지운 객체를 가리키는 항목은 대상이 없다는 경고로 드러난다.
		// 빼기를 먼저 해, 원본 컴포넌트를 떼고 관계된 타입을 붙인 경우에도 붙이기가 거절되지 않게 한다.
		ApplyPrefabRemovedComponents(*inner, *prefab, entry.prefabInstance->removedComponents, entryContext);
		ApplyPrefabAddedComponents(*inner, *prefab, entry.prefabInstance->addedComponents, entryContext);

		// 4) 남은 안쪽 객체의 소유 정보를 남긴다. 이 Prefab을 다시 놓을 때 객체마다 직접 소유한 인스턴스를 기준으로 ID를 계산하기 위해서다.
		//    원본이 직접 소유한 객체는 이 항목이, 원본 안에서도 중첩 소유인 객체는 그 소유 루트의 계산된 ID가 소유자다.
		//    루트는 이 목록을 담은 파일이 직접 소유하므로 남기지 않는다.
		if (outNestedOwners != nullptr)
		{
			std::unordered_set<ObjectID> remainingIDs;
			for (const GameObjectSnapshot& object : inner->objects)
			{
				remainingIDs.insert(object.objectID);
			}
			for (const auto& [sourceID, objectID] : inner->idBySource)
			{
				if (objectID == entry.objectID || !remainingIDs.contains(objectID)) { continue; }

				const auto nestedOwner = prefab->nestedOwners.find(sourceID);
				const PrefabObjectOwner owner = nestedOwner != prefab->nestedOwners.end()
					? PrefabObjectOwner{ inner->idBySource.at(nestedOwner->second.ownerID), nestedOwner->second.sourceID }
					: PrefabObjectOwner{ entry.objectID, sourceID };
				outNestedOwners->insert_or_assign(objectID, owner);
			}
		}

		// 5) 루트에 항목의 이름, 폴더, 활성 값, 배치, 추가 자식을 넣는다. 추가 자식은 원본 루트의 자식 뒤에 온다.
		GameObjectSnapshot& root = inner->objects.front();
		root.name = entry.name;
		root.folderPath = entry.folderPath;
		root.isActive = entry.isActive;
		if (!SetSnapshotTransform(root, entry.prefabInstance->transform))
		{
			LogPrefabFileError(entryContext, "prefab root has no TransformComponent");
			return false;
		}
		root.childObjectIDs.insert(root.childObjectIDs.end(), entry.childObjectIDs.begin(), entry.childObjectIDs.end());

		// 6) 항목 자리에 루트와 안쪽 객체를 차례로 둔다.
		for (GameObjectSnapshot& object : inner->objects)
		{
			expanded.push_back(std::move(object));
		}
	}

	objects = std::move(expanded);
	return true;
}

bool ExpandPrefab(Prefab& prefab, AssetManager& assets, std::string_view context)
{
	// 펼친 안쪽 객체의 소유 정보를 nestedOwners에 담아, 놓을 때 객체마다 직접 소유한 인스턴스를 기준으로 ID를 계산하게 한다.
	// LoadPrefab과 메모리에서 만든 Prefab이 이 함수 하나를 거쳐, 같은 파일 모양이면 같은 결과가 나오게 한다.
	return ExpandPrefabInstances(prefab.objects, &prefab.nestedOwners, assets, context);
}

bool CollapsePrefabInstances(std::vector<GameObjectSnapshot>& objects, AssetManager& assets, std::string_view context)
{
	// 표시가 붙은 루트 하나와, 원본 Prefab에서 계산한 그 인스턴스의 안쪽 객체 ID들이다.
	struct InstanceRoot
	{
		std::size_t index;
		std::string prefabPath;
		// 안쪽 ID 계산과 Override 비교에 함께 쓰는 원본이다. 캐시와 함께 소유한다.
		std::shared_ptr<const Prefab> prefab;
		std::unordered_set<ObjectID> innerIDs;
	};

	// 1) 표시가 붙은 루트마다 원본을 불러와 안쪽 객체 ID를 계산한다. 놓을 때와 같은 MakeInstanceObjectIDs를 쓴다.
	std::vector<InstanceRoot> roots;
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		const GameObjectSnapshot& object = objects[index];
		const ComponentSnapshot* marker = FindComponentSnapshot(object, "PrefabInstanceComponent");
		if (marker == nullptr) { continue; }

		const std::string objectContext = std::format("{}: {}", context, object.name);
		const std::string* prefabPath = FindFieldValue<std::string>(*marker, "prefabPath");
		if (prefabPath == nullptr || prefabPath->empty())
		{
			LogPrefabFileError(objectContext, "PrefabInstanceComponent has no prefabPath");
			return false;
		}
		const std::shared_ptr<const Prefab> prefab = assets.LoadPrefab(*prefabPath);
		if (prefab == nullptr)
		{
			LogPrefabFileError(objectContext, std::format("could not load the prefab {}", *prefabPath));
			return false;
		}

		InstanceRoot& root = roots.emplace_back(InstanceRoot{ index, *prefabPath, prefab, {} });
		for (const auto& [sourceID, innerID] : MakeInstanceObjectIDs(*prefab, object.objectID))
		{
			if (sourceID != prefab->rootObjectID)
			{
				root.innerIDs.insert(innerID);
			}
		}
	}

	// 2) 다른 인스턴스 안쪽에 있는 루트(중첩 인스턴스)는 바깥을 접을 때 함께 빠지므로 건너뛴다. 바깥 루트의 안쪽 ID를 모아 뺄 목록을 만든다.
	std::vector<const InstanceRoot*> outerRoots;
	std::unordered_set<ObjectID> removedIDs;
	for (const InstanceRoot& root : roots)
	{
		const ObjectID rootID = objects[root.index].objectID;
		const bool isNested = std::any_of(roots.begin(), roots.end(), [rootID](const InstanceRoot& other) { return other.innerIDs.contains(rootID); });
		if (isNested) { continue; }

		outerRoots.push_back(&root);
		removedIDs.insert(root.innerIDs.begin(), root.innerIDs.end());
	}

	// 3) 뺄 객체 아래에 원본에 없는 객체가 붙어 있으면 실패한다. 그대로 쓰면 그 객체의 부모 정보가 파일에서 사라져 다시 열면 루트가 된다.
	for (const GameObjectSnapshot& object : objects)
	{
		if (!removedIDs.contains(object.objectID)) { continue; }

		const bool hasAddedChild = std::any_of(object.childObjectIDs.begin(), object.childObjectIDs.end(), [&removedIDs](ObjectID child) { return !removedIDs.contains(child); });
		if (hasAddedChild)
		{
			LogPrefabFileError(std::format("{}: {}", context, object.name), "an object attached inside a prefab instance cannot be saved yet");
			return false;
		}
	}

	// 4) 바깥 루트마다 원본과 다른 값을 Override로 모은 뒤 인스턴스 항목으로 바꾼다. 원본에 없는 자식(나중에 붙인 객체)만 children에 남긴다.
	//    비교는 안쪽 객체를 빼기 전에 해야 하므로 5) 앞에서 한다. ID에서 지금 객체 위치로 가는 표로 같은 ID의 객체를 찾는다.
	std::unordered_map<ObjectID, std::size_t> indexByID;
	indexByID.reserve(objects.size());
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		indexByID.emplace(objects[index].objectID, index);
	}
	for (const InstanceRoot* root : outerRoots)
	{
		GameObjectSnapshot& object = objects[root->index];
		const std::string objectContext = std::format("{}: {}", context, object.name);
		const std::optional<Transform> transform = GetSnapshotTransform(object);
		if (!transform.has_value())
		{
			LogPrefabFileError(objectContext, "prefab instance root has no TransformComponent values");
			return false;
		}
		// 기대 객체는 Override와 추가 컴포넌트 비교가 함께 쓰도록 인스턴스마다 한 번만 만든다.
		const std::optional<ExpectedPrefabInstance> expected = MakeExpectedPrefabInstance(*root->prefab, object.objectID);
		if (!expected.has_value())
		{
			LogPrefabFileError(objectContext, "prefab root is not in its objects");
			return false;
		}
		object.prefabInstance = PrefabInstanceSnapshot{
			root->prefabPath,
			*transform,
			CollectPrefabOverrides(objects, indexByID, *expected, object.objectID),
			CollectPrefabRemovedObjects(indexByID, *root->prefab, *expected),
			CollectPrefabRemovedComponents(objects, indexByID, *expected),
			CollectPrefabAddedComponents(objects, indexByID, *expected) };
		object.components.clear();
		std::erase_if(object.childObjectIDs, [&removedIDs](ObjectID child) { return removedIDs.contains(child); });
	}

	// 5) 안쪽 객체를 뺀다. 불러올 때 펼치기가 같은 ID로 다시 만든다.
	std::erase_if(objects, [&removedIDs](const GameObjectSnapshot& object) { return removedIDs.contains(object.objectID); });
	return true;
}

namespace
{
	/**
	 * 루트 ID가 instanceRootID이고 원본이 prefabPath인 인스턴스의 안쪽 객체 ID(루트 제외)를 모은다. 살아 있는 객체와 스냅샷이 함께 쓴다.
	 * 원본을 읽지 못하면 objectName(로그용)으로 로그를 남기고 nullopt를 반환한다.
	 */
	std::optional<std::unordered_set<ObjectID>> CollectInstanceInnerIDs(ObjectID instanceRootID, const std::string& prefabPath, std::string_view objectName, AssetManager& assets)
	{
		const std::shared_ptr<const Prefab> prefab = assets.LoadPrefab(prefabPath);
		if (prefab == nullptr)
		{
			Log::Write(LogLevel::Error, "Prefab", std::format("{}: could not load the prefab {}", objectName, prefabPath));
			return std::nullopt;
		}

		std::unordered_set<ObjectID> innerIDs;
		for (const auto& [sourceID, innerID] : MakeInstanceObjectIDs(*prefab, instanceRootID))
		{
			if (sourceID != prefab->rootObjectID)
			{
				innerIDs.insert(innerID);
			}
		}
		return innerIDs;
	}

	/** object가 인스턴스 루트이면 표시의 원본 경로를, 아니면 nullopt를 돌려준다. 표시에 경로가 없으면 빈 경로라 원본 읽기가 실패로 드러낸다. */
	std::optional<std::string> FindInstancePrefabPath(const GameObjectSnapshot& object)
	{
		const ComponentSnapshot* marker = FindComponentSnapshot(object, "PrefabInstanceComponent");
		if (marker == nullptr) { return std::nullopt; }
		const std::string* path = FindFieldValue<std::string>(*marker, "prefabPath");
		return path != nullptr ? *path : std::string{};
	}

	/**
	 * 펼친 상태의 objects에 새 ID를 정해 옛 ID -> 새 ID 표로 돌려준다.
	 * 일반 객체와 가장 바깥 인스턴스 루트는 새로 뽑고, 인스턴스 안쪽 객체는 새 루트 ID로 계산한 ID를 받는다.
	 * 인스턴스의 원본을 읽지 못하면 로그를 남기고 nullopt를 반환한다.
	 */
	std::optional<std::unordered_map<ObjectID, ObjectID>> MakeNewObjectIDs(const std::vector<GameObjectSnapshot>& objects, AssetManager& assets, std::string_view context)
	{
		// 인스턴스 안쪽 ID는 펼칠 때와 같은 계산이어야 접기가 알아본다. 그래서 가장 바깥 인스턴스 루트마다 새 ID를 뽑고,
		// 그 원본을 옛 루트 ID로 계산한 ID와 새 루트 ID로 계산한 ID를 같은 원본 객체끼리 짝짓는다. 깊은 중첩도 이 계산에 함께 든다.
		struct NestedInstance
		{
			ObjectID rootID;
			// 캐시와 함께 소유한다. oldIDs를 만든 원본이다.
			std::shared_ptr<const Prefab> prefab;
			// 원본 ID -> 옛 계산된 ID
			std::unordered_map<ObjectID, ObjectID> oldIDs;
		};
		std::vector<NestedInstance> nestedInstances;
		std::unordered_set<ObjectID> nestedInnerIDs;
		std::unordered_set<ObjectID> objectIDs;
		objectIDs.reserve(objects.size());
		for (const GameObjectSnapshot& object : objects)
		{
			objectIDs.insert(object.objectID);
			const std::optional<std::string> path = FindInstancePrefabPath(object);
			if (!path.has_value()) { continue; }

			const std::shared_ptr<const Prefab> prefab = assets.LoadPrefab(*path);
			if (prefab == nullptr)
			{
				LogPrefabFileError(context, std::format("{}: could not load the prefab {}", object.name, *path));
				return std::nullopt;
			}
			const NestedInstance& instance = nestedInstances.emplace_back(NestedInstance{ object.objectID, prefab, MakeInstanceObjectIDs(*prefab, object.objectID) });
			for (const auto& [sourceID, oldID] : instance.oldIDs)
			{
				if (sourceID != prefab->rootObjectID)
				{
					nestedInnerIDs.insert(oldID);
				}
			}
		}

		std::unordered_map<ObjectID, ObjectID> newIDByOldID;
		for (const NestedInstance& instance : nestedInstances)
		{
			// 다른 인스턴스 안쪽의 중첩은 바깥 인스턴스의 계산에 이미 든다.
			if (nestedInnerIDs.contains(instance.rootID)) { continue; }

			const std::unordered_map<ObjectID, ObjectID> newIDs = MakeInstanceObjectIDs(*instance.prefab, ObjectID::Generate());
			for (const auto& [sourceID, oldID] : instance.oldIDs)
			{
				// 지운 원본 객체(removedObjects)는 objects에 없으므로 짝 표에 넣지 않는다.
				if (objectIDs.contains(oldID))
				{
					newIDByOldID.emplace(oldID, newIDs.at(sourceID));
				}
			}
		}
		// 나머지(일반 객체, 인스턴스에 나중에 붙인 객체)는 새로 뽑는다.
		for (const GameObjectSnapshot& object : objects)
		{
			if (!newIDByOldID.contains(object.objectID))
			{
				newIDByOldID.emplace(object.objectID, ObjectID::Generate());
			}
		}
		return newIDByOldID;
	}
}

bool IsInsidePrefabInstance(const GameObject& object, AssetManager& assets)
{
	// 안쪽 객체는 원본 계층을 따라 인스턴스 루트 아래에 있으므로 조상만 보면 된다. ID로 비교해, 나중에 붙인 객체는 안쪽으로 보지 않는다.
	for (const GameObject* ancestor = object.GetParent(); ancestor != nullptr; ancestor = ancestor->GetParent())
	{
		const PrefabInstanceComponent* marker = ancestor->GetComponent<PrefabInstanceComponent>();
		if (marker == nullptr) { continue; }

		// 원본을 읽지 못하면 안쪽인지 알 수 없다. 풀기가 바깥 인스턴스의 저장을 깨지 않도록 안쪽으로 본다.
		const std::optional<std::unordered_set<ObjectID>> innerIDs = CollectInstanceInnerIDs(ancestor->GetObjectID(), marker->GetPrefabPath(), ancestor->GetName(), assets);
		if (!innerIDs.has_value() || innerIDs->contains(object.GetObjectID())) { return true; }
	}
	return false;
}

bool UnpackPrefabInstance(GameObject& root, PrefabUnpackMode mode, AssetManager& assets)
{
	PrefabInstanceComponent* rootMarker = root.GetComponent<PrefabInstanceComponent>();
	if (rootMarker == nullptr)
	{
		Log::Write(LogLevel::Warning, "Prefab", std::format("{}: not a prefab instance root", root.GetName()));
		return false;
	}
	// 바깥 인스턴스 안의 중첩 인스턴스만 풀면, 바깥 인스턴스 기준으로는 원본과 다른 상태가 되어 바깥 인스턴스의 Override로 담아야 한다. 그런 형식이 없으므로 거절한다.
	if (IsInsidePrefabInstance(root, assets))
	{
		Log::Write(LogLevel::Warning, "Prefab", std::format("{}: inside another prefab instance, unpack the outer instance first", root.GetName()));
		return false;
	}

	// 1) 뗄 표시를 모두 모은다. 원본 읽기를 표시를 떼기 전에 끝내, 실패하면 아무것도 바뀌지 않게 한다.
	std::vector<std::pair<GameObject*, PrefabInstanceComponent*>> targets{ { &root, rootMarker } };
	if (mode == PrefabUnpackMode::Completely)
	{
		const std::optional<std::unordered_set<ObjectID>> innerIDs = CollectInstanceInnerIDs(root.GetObjectID(), rootMarker->GetPrefabPath(), root.GetName(), assets);
		if (!innerIDs.has_value()) { return false; }

		// 계층별 ID 규칙이라 깊은 중첩의 안쪽 객체도 이 집합에 든다. 집합 밖의 자식은 나중에 붙인 객체이므로 그 아래로 내려가지 않는다.
		std::vector<GameObject*> pending(root.GetChildren().begin(), root.GetChildren().end());
		while (!pending.empty())
		{
			GameObject* current = pending.back();
			pending.pop_back();
			if (!innerIDs->contains(current->GetObjectID())) { continue; }

			PrefabInstanceComponent* marker = current->GetComponent<PrefabInstanceComponent>();
			if (marker != nullptr)
			{
				targets.emplace_back(current, marker);
			}
			pending.insert(pending.end(), current->GetChildren().begin(), current->GetChildren().end());
		}
	}

	// 2) 표시를 뗀다. 객체, ID, 값은 그대로이고, 남은 중첩 인스턴스의 안쪽 ID도 계층별 규칙이라 바뀌지 않는다.
	//    대상은 모두 붙어 있는 PrefabInstanceComponent라 RemoveComponent가 거절할 경우가 없다.
	for (const auto& [object, marker] : targets)
	{
		if (!object->RemoveComponent(marker))
		{
			Log::Write(LogLevel::Error, "Prefab", std::format("{}: could not remove PrefabInstanceComponent", object->GetName()));
			return false;
		}
	}
	return true;
}

std::optional<PrefabFromSubtree> CreatePrefabFromSubtree(const SceneSnapshot& snapshot, ObjectID rootID, const std::string& prefabPath, AssetManager& assets)
{
	const std::vector<GameObjectSnapshot>& objects = snapshot.objects;
	const std::string context = std::format("create prefab {}", prefabPath);
	if (prefabPath.empty())
	{
		LogPrefabFileError(context, "prefab path is empty");
		return std::nullopt;
	}

	// ID에서 위치로, 자식 ID에서 부모 ID로 가는 표다.
	std::unordered_map<ObjectID, std::size_t> indexByID;
	std::unordered_map<ObjectID, ObjectID> parentByID;
	for (std::size_t index = 0; index < objects.size(); ++index)
	{
		indexByID.emplace(objects[index].objectID, index);
		for (ObjectID child : objects[index].childObjectIDs)
		{
			parentByID.emplace(child, objects[index].objectID);
		}
	}

	// 1) 루트를 검사한다.
	const auto rootIndex = indexByID.find(rootID);
	if (rootIndex == indexByID.end())
	{
		LogPrefabFileError(context, "root is not in the snapshot");
		return std::nullopt;
	}
	const GameObjectSnapshot& root = objects[rootIndex->second];
	// 루트가 인스턴스면 Prefab Variant가 되는데, 놓을 때 루트 표시의 경로를 덮어써 안쪽 원본 경로가 사라지는 한계가 있어 지원하지 않는다.
	if (FindInstancePrefabPath(root).has_value())
	{
		LogPrefabFileError(context, std::format("{} is already a prefab instance", root.name));
		return std::nullopt;
	}
	// 다른 인스턴스의 안쪽이면, 바깥 인스턴스에서 빠진 객체와 안쪽 아래에 붙은 새 인스턴스를 저장할 형식이 없어 거절한다.
	// IsInsidePrefabInstance와 같은 판단을 스냅샷의 부모 표로 한다. 원본을 읽지 못하면 안쪽인지 알 수 없어 거절한다.
	for (auto parent = parentByID.find(rootID); parent != parentByID.end(); parent = parentByID.find(parent->second))
	{
		const GameObjectSnapshot& ancestor = objects[indexByID.at(parent->second)];
		const std::optional<std::string> ancestorPath = FindInstancePrefabPath(ancestor);
		if (!ancestorPath.has_value()) { continue; }

		const std::optional<std::unordered_set<ObjectID>> innerIDs = CollectInstanceInnerIDs(ancestor.objectID, *ancestorPath, ancestor.name, assets);
		if (!innerIDs.has_value() || innerIDs->contains(rootID))
		{
			LogPrefabFileError(context, std::format("{} is inside the prefab instance {}", root.name, ancestor.name));
			return std::nullopt;
		}
	}

	// 2) 루트와 자손의 사본을 모은다. CopyGameObjects가 snapshot 순서로 담으므로 파일이 World 등록 순서를 따른다.
	//    루트는 1)에서 snapshot에 있음을 확인했으므로 실패하지 않지만, 실패하면 이유는 CopyGameObjects가 로그로 남긴다.
	std::optional<GameObjectCopy> subtree = CopyGameObjects(snapshot, { rootID });
	if (!subtree.has_value()) { return std::nullopt; }
	SceneSnapshot prefabSnapshot;
	prefabSnapshot.objects = std::move(subtree->objects);

	// 3) 옛 ID -> Prefab 안 ID 짝 표를 만들고 사본의 ID를 바꾼다. 컴포넌트 참조 안의 ID도 같은 짝 표로 바꾼다.
	//    ID를 모두 새로 정해 Prefab 파일이 Level의 ID와 무관하게 한다. 자손 인스턴스의 안쪽 ID는 5)의 접기가 알아보도록 새 루트 ID로 계산된다.
	std::optional<std::unordered_map<ObjectID, ObjectID>> newIDs = MakeNewObjectIDs(prefabSnapshot.objects, assets, context);
	if (!newIDs.has_value()) { return std::nullopt; }
	std::unordered_map<ObjectID, ObjectID> prefabIDByOldID = std::move(*newIDs);
	ReplaceObjectIDs(prefabSnapshot.objects, prefabIDByOldID);

	// 4) 바깥을 가리키는 참조를 찾는다. 짝 표에 없던 옛 ID는 그대로 남아 목록 밖이 된다. 펼친 상태라 중첩 안쪽을 가리키는 참조도 함께 확인된다.
	if (!ValidateSnapshotReferences(prefabSnapshot))
	{
		LogPrefabFileError(context, "an object refers to an object outside the prefab");
		return std::nullopt;
	}

	// 5) 자손 인스턴스를 인스턴스 항목으로 접는다. 그 인스턴스의 Override도 이때 새 Prefab 기준으로 계산된다.
	if (!CollapsePrefabInstances(prefabSnapshot.objects, assets, context)) { return std::nullopt; }

	const ObjectID prefabRootID = prefabIDByOldID.at(rootID);
	return PrefabFromSubtree{ Prefab{ std::move(prefabSnapshot.objects), prefabRootID, prefabPath, {} }, std::move(prefabIDByOldID) };
}

bool ReplaceSubtreeWithInstance(SceneSnapshot& snapshot, ObjectID rootID, const PrefabFromSubtree& created, AssetManager& assets)
{
	const std::string context = std::format("create prefab {}", created.prefab.path);
	const bool hasRoot = std::any_of(snapshot.objects.begin(), snapshot.objects.end(), [rootID](const GameObjectSnapshot& object) { return object.objectID == rootID; });
	if (!hasRoot)
	{
		LogPrefabFileError(context, "root is not in the snapshot");
		return false;
	}

	// 1) 파일 모양을 LoadPrefab과 같은 ExpandPrefab으로 펼친다. 파일을 저장한 뒤 처음 불러올 때와 같은 결과다.
	Prefab expanded = created.prefab;
	if (!ExpandPrefab(expanded, assets, context)) { return false; }

	// 2) 인스턴스 객체를 만든다. 루트는 rootID를 받고 표시가 붙는다. 이름과 Transform은 CreatePrefabFromSubtree가 원래 루트 값을 담았으므로 그대로다.
	std::optional<PrefabInstanceObjects> instance = MakeInstanceObjects(expanded, rootID);
	if (!instance.has_value())
	{
		LogPrefabFileError(context, "prefab root is not in its objects");
		return false;
	}

	// 3) 옛 ID -> 새 ID 표를 만든다. 옛 ID -> Prefab 안 ID -> 이 인스턴스의 계산된 ID 순서로 잇는다. 루트는 rootID 그대로다.
	std::unordered_map<ObjectID, ObjectID> newIDByOldID;
	newIDByOldID.reserve(created.prefabIDByOldID.size());
	for (const auto& [oldID, prefabID] : created.prefabIDByOldID)
	{
		// CreatePrefabFromSubtree와 같은 계산이라 없으면 내부 오류다.
		const auto newID = instance->idBySource.find(prefabID);
		if (newID == instance->idBySource.end())
		{
			LogPrefabFileError(context, "an object is missing from the expanded prefab");
			return false;
		}
		newIDByOldID.emplace(oldID, newID->second);
	}

	// 4) 밖의 객체(자손이 아닌 객체)를 모아, 자손을 가리키던 참조를 새 ID로 바꾼다. 자손 목록은 짝 표의 키다(CreatePrefabFromSubtree가 모은 자손).
	//    짝 표의 키는 자손 ID뿐이라 밖의 객체 자기 ID는 바뀌지 않고, 부모의 자식 목록에 든 rootID는 rootID 그대로다.
	std::vector<GameObjectSnapshot> outsideObjects;
	outsideObjects.reserve(snapshot.objects.size());
	for (const GameObjectSnapshot& object : snapshot.objects)
	{
		if (!created.prefabIDByOldID.contains(object.objectID))
		{
			outsideObjects.push_back(object);
		}
	}
	ReplaceObjectIDs(outsideObjects, newIDByOldID);

	// 5) 원래 순서대로 새 목록을 만든다. 루트 자리에 인스턴스 객체(루트, 안쪽 순서)를 두고, 다른 자손은 빼고, 밖의 객체는 4)의 결과를 쓴다.
	std::vector<GameObjectSnapshot> objects;
	objects.reserve(outsideObjects.size() + instance->objects.size());
	auto outside = outsideObjects.begin();
	for (const GameObjectSnapshot& object : snapshot.objects)
	{
		if (object.objectID == rootID)
		{
			objects.insert(objects.end(), std::make_move_iterator(instance->objects.begin()), std::make_move_iterator(instance->objects.end()));
			continue;
		}
		if (created.prefabIDByOldID.contains(object.objectID)) { continue; }

		objects.push_back(std::move(*outside));
		++outside;
	}

	// 6) 활성 카메라가 자손 안에 있었으면 새 ID로 바꾼다.
	const auto camera = newIDByOldID.find(snapshot.activeCameraObjectID);
	if (camera != newIDByOldID.end())
	{
		snapshot.activeCameraObjectID = camera->second;
	}

	snapshot.objects = std::move(objects);
	return true;
}

bool PasteGameObjects(const GameObjectCopy& copy, World& world, AssetManager& assets, std::vector<GameObject*>& outRoots)
{
	const std::string_view context = "paste";
	if (copy.roots.empty())
	{
		LogPrefabFileError(context, "nothing to paste");
		return false;
	}

	// 1) 사본에 새 ID를 준다. copy는 그대로 두어 여러 번 붙여넣을 수 있게 한다.
	//    짝 표에 없는 ID(함께 복사하지 않은 객체를 가리키는 참조)는 그대로 남아 world의 원래 객체를 가리킨다.
	std::vector<GameObjectSnapshot> objects = copy.objects;
	const std::optional<std::unordered_map<ObjectID, ObjectID>> newIDs = MakeNewObjectIDs(objects, assets, context);
	if (!newIDs.has_value()) { return false; }
	ReplaceObjectIDs(objects, *newIDs);

	// 2) world에 만든다. 실패하면 RestoreGameObjects가 이번에 만든 객체만 삭제 예정으로 표시한다.
	std::vector<GameObject*> created;
	if (!RestoreGameObjects(objects, world, SnapshotReferenceScope::World, created)) { return false; }

	// 3) 맨 위 객체를 복사할 때의 부모에 붙인다. SetParent는 Transform을 바꾸지 않으므로 원본과 같은 자리에 놓인다.
	std::vector<GameObject*> roots;
	roots.reserve(copy.roots.size());
	for (const GameObjectCopy::Root& root : copy.roots)
	{
		GameObject* object = world.FindGameObject(newIDs->at(root.objectID));
		GameObject* parent = root.parentObjectID.IsValid() ? world.FindGameObject(root.parentObjectID) : nullptr;
		// 부모가 없어졌거나 삭제 예정이면 루트로 둔다.
		if (parent != nullptr && !parent->IsPendingDestroy() && !object->SetParent(parent))
		{
			Log::Write(LogLevel::Warning, "Prefab", std::format("{}: could not attach to {}, pasted as a root", object->GetName(), parent->GetName()));
		}
		roots.push_back(object);
	}

	// 원래 부모에 붙인 뒤에 시작해 BeginPlay가 놓인 자리를 보게 한다.
	for (GameObject* object : roots) { world.FinishSpawning(*object); }

	outRoots = std::move(roots);
	return true;
}
