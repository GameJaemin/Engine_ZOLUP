#include "TypeRegistry.h"

#include "Component/Component.h"
#include "Core/Log.h"
#include "UI/PanelSlot.h"
#include "UI/Widget.h"

#include <cassert>
#include <format>

namespace
{
	/** parent부터 위로 따라가는 부모 체인에 target이 있으면 true를 반환한다. */
	template <typename Base>
	bool IsInParentChain(const TypeInfo<Base>* parent, const TypeInfo<Base>* target)
	{
		const TypeInfo<Base>* current = parent;
		while (current != nullptr)
		{
			if (current == target) { return true; }
			current = current->parent;
		}
		return false;
	}
}

template <typename Base>
TypeRegistry<Base>* TypeRegistry<Base>::instance = nullptr;

template <typename Base>
TypeRegistry<Base>::TypeRegistry()
{
	static_assert(std::is_polymorphic_v<Base>, "Base must have virtual functions so typeid returns the actual type.");
	assert(instance == nullptr && "TypeRegistry는 Base마다 한 번에 하나만 존재해야 한다.");
	instance = this;
}

template <typename Base>
TypeRegistry<Base>::~TypeRegistry()
{
	if (instance == this) { instance = nullptr; }
}

template <typename Base>
TypeRegistry<Base>& TypeRegistry<Base>::Get()
{
	assert(instance != nullptr && "TypeRegistry가 없을 때 Get을 호출했다.");
	return *instance;
}

template <typename Base>
const TypeInfo<Base>* TypeRegistry<Base>::AddType(std::string_view name, std::type_index type, const std::type_info* parentType, std::function<std::unique_ptr<Base>()> create, std::function<bool(const Base&)> isInstance, TypeDisplay display)
{
	if (name.empty())
	{
		Log::Write(LogLevel::Error, "TypeRegistry", "Type name is empty");
		return nullptr;
	}
	if (typesByName.find(name) != typesByName.end())
	{
		Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: name is already registered", name));
		return nullptr;
	}
	if (typesByType.find(type) != typesByType.end())
	{
		Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: type is already registered", name));
		return nullptr;
	}

	const TypeInfo<Base>* parent = nullptr;
	if (parentType != nullptr)
	{
		const auto foundParent = typesByType.find(std::type_index(*parentType));
		if (foundParent == typesByType.end())
		{
			Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: parent type is not registered", name));
			return nullptr;
		}
		parent = foundParent->second;
	}

	if (!IsHierarchyConsistent(name, parent, create, isInstance)) { return nullptr; }

	std::unique_ptr<TypeInfo<Base>> info = std::make_unique<TypeInfo<Base>>();
	info->name = std::string(name);
	info->type = type;
	info->parent = parent;
	info->create = std::move(create);
	info->isInstance = std::move(isInstance);
	info->display = display;

	TypeInfo<Base>* added = info.get();
	types.push_back(std::move(info));
	typesByName.emplace(added->name, added);
	typesByType.emplace(type, added);
	return added;
}

template <typename Base>
bool TypeRegistry<Base>::IsHierarchyConsistent(std::string_view name, const TypeInfo<Base>* parent, const std::function<std::unique_ptr<Base>()>& create, const std::function<bool(const Base&)>& isInstance) const
{
	// 새 타입이 이미 등록된 타입의 자손인데 그 타입이 부모 체인에 없으면 중간 부모를 건너뛴 것이다.
	if (create)
	{
		const std::unique_ptr<Base> probe = create();
		for (const std::unique_ptr<TypeInfo<Base>>& registered : types)
		{
			if (!registered->isInstance(*probe)) { continue; }
			if (IsInParentChain(parent, registered.get())) { continue; }

			Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: skipped registered base type {}", name, registered->name));
			return false;
		}
	}

	// 이미 등록된 타입이 새 타입의 자손이면 새 타입이 자식보다 늦게 등록된 것이다.
	for (const std::unique_ptr<TypeInfo<Base>>& registered : types)
	{
		if (!registered->create) { continue; }

		const std::unique_ptr<Base> probe = registered->create();
		if (isInstance(*probe))
		{
			Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: registered after derived type {}", name, registered->name));
			return false;
		}
	}

	return true;
}

template <typename Base>
bool TypeRegistry<Base>::AddFieldInfo(std::type_index type, FieldInfo<Base> field)
{
	if (field.name.empty())
	{
		Log::Write(LogLevel::Error, "TypeRegistry", "Field name is empty");
		return false;
	}

	const auto found = typesByType.find(type);
	if (found == typesByType.end())
	{
		Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}: type is not registered", field.name));
		return false;
	}
	TypeInfo<Base>* owner = found->second;

	// owner의 조상(자신 포함)이나 자손에 같은 이름이 있으면 부모 속성과 합쳐 볼 때 이름이 겹친다.
	for (const std::unique_ptr<TypeInfo<Base>>& registered : types)
	{
		if (!IsInParentChain<Base>(owner, registered.get()) && !IsInParentChain<Base>(registered.get(), owner)) { continue; }

		for (const FieldInfo<Base>& existing : registered->fields)
		{
			if (existing.name != field.name) { continue; }

			Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}.{}: field name is already used by {}", owner->name, field.name, registered->name));
			return false;
		}
	}

	owner->fields.push_back(std::move(field));
	return true;
}

template <typename Base>
bool TypeRegistry<Base>::ValidateFieldConditions() const
{
	bool isValid = true;
	for (const std::unique_ptr<TypeInfo<Base>>& type : types)
	{
		for (const FieldInfo<Base>& field : type->fields)
		{
			if (!field.display.visibleWhen.has_value()) { continue; }

			// 자기 타입과 부모에서만 찾는다. 부모 속성이 자식 속성에 기대면 다른 자식에서는 조건 속성이 없다.
			const FieldInfo<Base>* target = FindField(*type, field.display.visibleWhen->field);
			if (IsValidFieldCondition(field, target)) { continue; }

			Log::Write(LogLevel::Error, "TypeRegistry", std::format("{}.{}: visibleWhen must name another int or bool field and list at least one value", type->name, field.name));
			isValid = false;
		}
	}
	return isValid;
}

template <typename Base>
const TypeInfo<Base>* TypeRegistry<Base>::FindByName(std::string_view name) const
{
	const auto found = typesByName.find(name);
	if (found == typesByName.end()) { return nullptr; }
	return found->second;
}

template <typename Base>
const TypeInfo<Base>* TypeRegistry<Base>::Find(const Base& object) const
{
	// Base는 가상 함수가 있어 typeid가 선언 타입이 아닌 실제 타입을 돌려준다.
	const auto found = typesByType.find(std::type_index(typeid(object)));
	if (found == typesByType.end()) { return nullptr; }
	return found->second;
}

template <typename Base>
const TypeInfo<Base>* TypeRegistry<Base>::FindByType(std::type_index type) const
{
	const auto found = typesByType.find(type);
	if (found == typesByType.end()) { return nullptr; }
	return found->second;
}

template <typename Base>
void TypeRegistry<Base>::ForEachField(const TypeInfo<Base>& type, const std::function<void(const FieldInfo<Base>&)>& visit)
{
	// 부모를 먼저 방문해 color, intensity 같은 공통 속성이 자식 속성보다 앞에 오게 한다.
	if (type.parent != nullptr) { ForEachField(*type.parent, visit); }

	for (const FieldInfo<Base>& field : type.fields) { visit(field); }
}

template <typename Base>
const FieldInfo<Base>* TypeRegistry<Base>::FindField(const TypeInfo<Base>& type, std::string_view fieldName)
{
	const TypeInfo<Base>* current = &type;
	while (current != nullptr)
	{
		for (const FieldInfo<Base>& field : current->fields)
		{
			if (field.name == fieldName) { return &field; }
		}
		current = current->parent;
	}
	return nullptr;
}

template <typename Base>
void TypeRegistry<Base>::ForEachType(const std::function<void(const TypeInfo<Base>&)>& visit) const
{
	// typesByName은 std::map이라 이름 순서로 돈다.
	for (const auto& [name, type] : typesByName) { visit(*type); }
}

template <typename Base>
bool TypeRegistry<Base>::HasSavedField(const TypeInfo<Base>& type)
{
	for (const TypeInfo<Base>* current = &type; current != nullptr; current = current->parent)
	{
		for (const FieldInfo<Base>& field : current->fields)
		{
			if (!field.isTransient) { return true; }
		}
	}
	return false;
}

template <typename Base>
bool TypeRegistry<Base>::IsReferenceField(const FieldInfo<Base>& field)
{
	// 빈 목록은 원소로 종류를 알 수 없으므로 원소 기본값의 종류를 본다.
	return std::holds_alternative<ComponentReference>(field.valuePrototype)
		|| (field.elementPrototype.has_value() && std::holds_alternative<ComponentReference>(*field.elementPrototype));
}

template <typename Base>
bool TypeRegistry<Base>::AreTypesRelated(const TypeInfo<Base>& a, const TypeInfo<Base>& b)
{
	// IsInParentChain은 자신부터 보므로 같은 타입도 여기서 걸린다.
	return IsInParentChain(&a, &b) || IsInParentChain(&b, &a);
}

// 템플릿이 아닌 멤버의 본문을 이 파일에서만 만든다. 새 Base를 쓰려면 여기에 한 줄 더한다.
template class TypeRegistry<Component>;
template class TypeRegistry<Widget>;
template class TypeRegistry<PanelSlot>;
