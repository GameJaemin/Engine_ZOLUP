#pragma once

#include "Reflection/FieldValue.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

/** Base 계열 타입의 속성 하나의 이름, 읽기와 쓰기 함수 및 표시 정보다. 이 속성을 등록한 TypeInfo가 소유한다. */
template <typename Base>
struct FieldInfo
{
	// 같은 타입과 그 부모, 자손 사이에서 유일한 이름이다. camelCase로 쓰고 단위가 있으면 이름에 붙인다.
	std::string name;
	// object의 현재 값을 반환한다. 이 속성을 등록한 타입이나 그 파생 타입의 객체만 넘긴다.
	// 컴포넌트 참조(목록이면 원소 하나라도)가 CanReferenceComponent를 통과하지 못하면 비어 있는 optional을 반환한다.
	std::function<std::optional<FieldValue>(const Base&)> get;
	// value를 object에 쓴다. 값 타입이 다르거나, 값에 유한하지 않은 수가 있거나, setter가 거부하면 false를 반환한다.
	std::function<bool(Base&, const FieldValue&)> set;
	FieldDisplay display;
	// true면 저장과 Play 복제에서 빼고 Inspector 편집에만 쓴다. 이 속성이 바꾸는 상태는 저장되는 다른 속성에도 담겨 있어야 한다.
	bool isTransient = false;
	// 값 하나의 기본값이다. 담긴 타입이 값의 종류이며, 에셋 참조면 에셋 타입, 컴포넌트 참조면 가리키는 타입도 알려 준다.
	// 목록 속성이면 빈 FieldList이고, 원소 종류는 elementPrototype이 알려 준다.
	FieldValue valuePrototype;
	// 목록 속성일 때 원소 하나의 기본값이다. 원소 타입을 알려 주며, 원소를 추가할 때 처음 값으로 쓴다. 목록이 아니면 비어 있다.
	std::optional<FieldScalar> elementPrototype;
};

/** Base 계열 타입 하나의 등록 정보다. TypeRegistry<Base>가 소유한다. */
template <typename Base>
struct TypeInfo
{
	// 등록부 안에서 유일한 타입 이름이다. 클래스 이름을 쓴다.
	std::string name;
	// 등록한 C++ 타입이다. 파일에서 읽은 타입 이름을 컴포넌트 참조의 타입으로 바꿀 때 쓴다.
	std::type_index type = typeid(void);
	// 부모 타입의 정보다. Base를 직접 상속하면 nullptr이다. 같은 등록부가 소유한다.
	const TypeInfo* parent = nullptr;
	// 기본 생성자가 공개되지 않아 직접 만들 수 없는 타입이면 비어 있다.
	std::function<std::unique_ptr<Base>()> create;
	// object가 이 타입이거나 이 타입의 파생 타입이면 true를 반환한다. 직접 만들 수 없는 타입도 채운다.
	std::function<bool(const Base&)> isInstance;
	// 이 타입이 직접 등록한 속성이다. 부모의 속성은 parent를 따라가 얻는다.
	std::vector<FieldInfo<Base>> fields;
	// Inspector 표시 정보다. 부모에서 물려받지 않으며 타입마다 따로 정한다.
	TypeDisplay display;
};

/**
 * Base를 상속한 타입의 이름, 부모, 생성 함수 및 속성을 보관하고 이름 또는 실제 타입으로 찾는다.
 * Base마다 Engine이 값으로 하나씩 소유하며 Get으로 어디서든 빌려 쓴다. Base마다 한 번에 하나만 존재해야 하고 메인 스레드에서 사용한다.
 * Base는 가상 함수가 있는 타입이어야 하며, TypeRegistry.cpp에서 명시적으로 인스턴스화한 타입만 쓸 수 있다.
 */
template <typename Base>
class TypeRegistry
{
	// 생성과 소멸
public:
	/** 이 등록부를 Get의 대상으로 등록한다. 같은 Base의 등록부가 이미 등록되어 있으면 안 된다. */
	TypeRegistry();

	/** Get의 등록을 해제한다. */
	~TypeRegistry();

	TypeRegistry(const TypeRegistry&) = delete;
	TypeRegistry& operator=(const TypeRegistry&) = delete;
	TypeRegistry(TypeRegistry&&) = delete;
	TypeRegistry& operator=(TypeRegistry&&) = delete;

	// 전역 접근
public:
	/** 등록된 등록부를 빌려준다. 등록부가 살아 있는 동안(엔진 생성부터 소멸까지)만 호출한다. */
	static TypeRegistry& Get();

private:
	// 비소유. 생성자에서 등록하고 소멸자에서 비운다. 등록된 등록부가 없으면 nullptr이다.
	static TypeRegistry* instance;

	// 등록
public:
	/**
	 * T를 name으로 등록한다. Parent는 T의 부모이며 Base가 아니면 먼저 등록되어 있어야 한다.
	 * 이름이 비었거나, 이름이나 타입이 이미 있거나, 부모가 등록되지 않았거나,
	 * 등록된 중간 부모를 건너뛰었거나, 이미 등록된 자식보다 늦게 등록하면 로그를 남기고 nullptr을 반환한다.
	 * 상속 검사를 위해 등록 중에 어디에도 붙이지 않은 임시 객체를 만들고 지우므로, 기본 생성과 소멸에는 부작용이 없어야 한다.
	 * display는 Inspector 표시 정보이며 생략하면 기본값(내부용 아님, Inspector에서 추가와 제거 가능)을 쓴다.
	 * 반환한 포인터는 등록부가 소멸할 때까지 유효하다.
	 */
	template <typename T, typename Parent>
	const TypeInfo<Base>* Register(std::string_view name, TypeDisplay display = {});

	/**
	 * T의 속성 fieldName을 getter와 setter로 등록한다. T는 먼저 Register되어 있어야 한다.
	 * setter는 getter의 값 타입을 받고 void 또는 bool(성공 여부)을 반환해야 한다.
	 * display는 Inspector 표시 정보이며 생략하면 기본값(자동 이름, 편집 가능)을 쓴다.
	 * isTransient는 FieldInfo::isTransient의 계약을 따른다.
	 * 이름이 비었거나 T와 그 부모, 자손에 같은 이름이 있으면 로그를 남기고 false를 반환한다.
	 */
	template <typename T, typename Getter, typename Setter>
	bool AddField(std::string_view fieldName, Getter getter, Setter setter, FieldDisplay display = {}, bool isTransient = false);

private:
	/** Register의 타입 독립 부분이다. parentType이 nullptr이면 Base를 직접 상속한 타입이다. */
	const TypeInfo<Base>* AddType(std::string_view name, std::type_index type, const std::type_info* parentType, std::function<std::unique_ptr<Base>()> create, std::function<bool(const Base&)> isInstance, TypeDisplay display);

	/**
	 * 새 타입의 부모 체인이 이미 등록된 타입들과의 실제 상속 관계와 맞는지 임시 객체로 확인한다.
	 * 맞지 않으면 로그를 남기고 false를 반환한다. 임시 객체는 만들 수 있는 타입(create가 있는 타입)으로만 만든다.
	 */
	bool IsHierarchyConsistent(std::string_view name, const TypeInfo<Base>* parent, const std::function<std::unique_ptr<Base>()>& create, const std::function<bool(const Base&)>& isInstance) const;

	/** AddField의 타입 독립 부분이다. 검사를 통과하면 field를 type의 fields에 넣는다. */
	bool AddFieldInfo(std::type_index type, FieldInfo<Base> field);

	/**
	 * 객체 쪽 값 하나를 속성 표에 담을 값으로 바꾼다. source는 이 값을 가진 객체이며 nullptr이 아닌 컴포넌트 참조를 담을 때만 쓴다.
	 * 컴포넌트 참조가 CanReferenceComponent를 통과하지 못하면(source가 nullptr인 경우 포함) 비어 있는 optional을 반환한다.
	 */
	template <typename Value>
	static std::optional<FieldStoredType<Value>> ToStoredValue(const Value& value, const Base* source);

	/**
	 * 속성 표의 값 하나를 객체 쪽 값으로 되돌린다. target은 컴포넌트 참조를 찾을 World를 정한다.
	 * 유한하지 않은 수가 있거나, 다른 타입의 참조이거나, 참조한 컴포넌트를 찾지 못하면 비어 있는 optional을 반환한다.
	 */
	template <typename Value>
	static std::optional<Value> FromStoredValue(const FieldStoredType<Value>& stored, Base& target);

	/** 객체 쪽 값(목록 포함)을 속성 표의 값으로 담는다. 원소 하나라도 담을 수 없으면 비어 있는 optional을 반환한다. */
	template <typename Value>
	static std::optional<FieldValue> StoreFieldValue(const Value& value, const Base& source);

	/** StoreFieldValue의 반대 방향이다. value의 타입이 다르거나 원소 하나라도 되돌릴 수 없으면 비어 있는 optional을 반환한다. */
	template <typename Value>
	static std::optional<Value> LoadFieldValue(const FieldValue& value, Base& target);

	// 조회
public:
	/** 이름으로 등록 정보를 찾는다. 없으면 nullptr을 반환한다. */
	const TypeInfo<Base>* FindByName(std::string_view name) const;

	/** object의 실제 타입 정보를 찾는다. 등록되지 않은 타입이면 nullptr을 반환한다. */
	const TypeInfo<Base>* Find(const Base& object) const;

	/** C++ 타입으로 등록 정보를 찾는다. 등록되지 않은 타입이면 nullptr을 반환한다. */
	const TypeInfo<Base>* FindByType(std::type_index type) const;

	/** type의 가장 위 부모 속성부터 type 자신의 속성까지 순서대로 visit을 호출한다. */
	static void ForEachField(const TypeInfo<Base>& type, const std::function<void(const FieldInfo<Base>&)>& visit);

	/** type과 그 부모 타입에서 이름이 fieldName인 속성을 찾는다. 이름은 조상과 자손 사이에서 유일하므로 결과는 하나다. 없으면 nullptr를 반환한다. */
	static const FieldInfo<Base>* FindField(const TypeInfo<Base>& type, std::string_view fieldName);

	/** 등록된 모든 타입을 이름 순서로 visit에 넘긴다. */
	void ForEachType(const std::function<void(const TypeInfo<Base>&)>& visit) const;

	/** type이나 그 부모에 저장되는 속성(isTransient가 아닌 속성)이 하나라도 있으면 true를 반환한다. 없는 타입은 CaptureWorld가 담지 못한다. */
	static bool HasSavedField(const TypeInfo<Base>& type);

	/** field가 컴포넌트 참조이거나 그 목록이면 true다. 이런 값은 컴포넌트가 World의 객체에 붙은 뒤에만 쓸 수 있다. */
	static bool IsReferenceField(const FieldInfo<Base>& field);

	/**
	 * a와 b가 같은 타입이거나 한쪽이 다른 쪽의 조상이면 true를 반환한다. 부모만 같은 형제 타입은 false다.
	 * ComponentReference가 객체당 같은 타입 하나라는 규칙에 기대므로, 이런 두 컴포넌트 타입은 한 객체에 함께 붙이지 않는다.
	 */
	static bool AreTypesRelated(const TypeInfo<Base>& a, const TypeInfo<Base>& b);

private:
	// 등록 정보를 소유한다. parent와 색인이 주소를 가리키므로 등록이 늘어도 주소가 바뀌지 않게 따로 할당한다.
	std::vector<std::unique_ptr<TypeInfo<Base>>> types;
	// std::less<>로 string_view 조회 시 임시 문자열을 만들지 않는다.
	std::map<std::string, const TypeInfo<Base>*, std::less<>> typesByName;
	// AddFieldInfo가 찾은 타입의 fields에 추가하므로 수정 가능한 포인터를 담는다.
	std::unordered_map<std::type_index, TypeInfo<Base>*> typesByType;
};

template <typename Base>
template <typename T, typename Parent>
const TypeInfo<Base>* TypeRegistry<Base>::Register(std::string_view name, TypeDisplay display)
{
	static_assert(std::is_base_of_v<Base, T>, "T must derive from Base.");
	static_assert(std::is_base_of_v<Parent, T>, "Parent must be a base of T.");
	static_assert(!std::is_same_v<T, Parent>, "T cannot be its own parent.");

	// 기본 생성자가 공개되지 않은 타입은 거짓 분기라 make_unique 코드가 만들어지지 않는다.
	std::function<std::unique_ptr<Base>()> create;
	if constexpr (std::is_default_constructible_v<T>)
	{
		create = [] { return std::make_unique<T>(); };
	}

	// dynamic_cast는 실제 객체가 T이거나 T의 파생일 때만 nullptr이 아닌 값을 준다.
	std::function<bool(const Base&)> isInstance = [](const Base& object) { return dynamic_cast<const T*>(&object) != nullptr; };

	const std::type_info* parentType = std::is_same_v<Parent, Base> ? nullptr : &typeid(Parent);

	return AddType(name, std::type_index(typeid(T)), parentType, std::move(create), std::move(isInstance), display);
}

template <typename Base>
template <typename T, typename Getter, typename Setter>
bool TypeRegistry<Base>::AddField(std::string_view fieldName, Getter getter, Setter setter, FieldDisplay display, bool isTransient)
{
	static_assert(std::is_base_of_v<Base, T>, "T must derive from Base.");

	// getter가 const 참조를 반환해도 값 타입만 남긴다.
	using Value = std::remove_cvref_t<std::invoke_result_t<Getter&, const T&>>;
	// vector면 원소 타입이고, 아니면 Value 자신이다.
	using Element = typename FieldElementOf<Value>::Type;
	// vector는 FieldList로 담고, 그 밖은 값 하나로 담는다.
	using StoredValue = std::conditional_t<IsFieldVector<Value>, FieldList, FieldStoredType<Value>>;
	static_assert(IsFieldValueType<StoredValue>, "Getter must return a FieldValue type, shared_ptr<const Asset>, const Component* or std::vector of them.");

	using SetResult = std::invoke_result_t<Setter&, T&, const Value&>;
	static_assert(std::is_void_v<SetResult> || std::is_same_v<SetResult, bool>, "Setter must return void or bool.");

	FieldInfo<Base> field;
	field.name = std::string(fieldName);
	field.display = std::move(display);
	field.isTransient = isTransient;
	if constexpr (IsFieldVector<Value>)
	{
		static_assert(!IsFieldVector<Element>, "Nested vectors are not supported.");
		static_assert(IsVariantAlternative<FieldStoredType<Element>, FieldScalar>, "Vector element must be a FieldScalar type, shared_ptr<const Asset> or const Component*.");
		field.valuePrototype = FieldList{};
		// 기본값의 참조는 nullptr라 담을 객체가 필요 없고 항상 성공한다.
		field.elementPrototype = FieldScalar(*ToStoredValue<Element>(Element{}, nullptr));
	}
	else
	{
		// 기본값의 참조는 nullptr라 담을 객체가 필요 없고 항상 성공한다.
		field.valuePrototype = FieldValue(*ToStoredValue<Value>(Value{}, nullptr));
	}

	// T 이상의 타입에만 등록되므로 넘어온 object는 실제로 T이거나 T의 파생이다.
	field.get = [getter](const Base& object) -> std::optional<FieldValue>
	{
		return StoreFieldValue<Value>(std::invoke(getter, static_cast<const T&>(object)), object);
	};
	field.set = [setter](Base& object, const FieldValue& value)
	{
		// 되돌리지 못하면 객체를 바꾸지 않는다.
		std::optional<Value> converted = LoadFieldValue<Value>(value, object);
		if (!converted.has_value()) { return false; }

		T& target = static_cast<T&>(object);
		// SetPosition처럼 void를 반환하는 setter는 항상 성공으로 본다.
		if constexpr (std::is_void_v<SetResult>)
		{
			std::invoke(setter, target, *converted);
			return true;
		}
		else { return std::invoke(setter, target, *converted); }
	};
	return AddFieldInfo(std::type_index(typeid(T)), std::move(field));
}

template <typename Base>
template <typename Value>
std::optional<FieldStoredType<Value>> TypeRegistry<Base>::ToStoredValue(const Value& value, const Base* source)
{
	if constexpr (IsAssetPointer<Value>)
	{
		return AssetReference(value);
	}
	else if constexpr (IsComponentPointer<Value>)
	{
		// 컴포넌트 참조는 World의 객체 ID로 담으므로 컴포넌트 등록부에서만 쓸 수 있다.
		static_assert(std::is_same_v<Base, Component>, "Component pointer fields are only supported for Component types.");

		// 주소 대신 소유 객체 ID와 타입으로 담는다. 무효 ID는 의도적으로 가리키지 않는 nullptr에만 쓴다.
		using Referenced = std::remove_cv_t<std::remove_pointer_t<Value>>;
		const std::type_index referencedType(typeid(Referenced));
		if (value == nullptr) { return ComponentReference{ ObjectID{}, referencedType }; }

		// 다른 World나 등록되지 않은 객체의 컴포넌트는 ID로 나타낼 수 없어 무효 ID로 바꾸지 않고 실패로 돌려준다.
		const std::optional<ObjectID> objectID = FindReferenceObjectID(source, *value);
		if (!objectID.has_value()) { return std::nullopt; }
		return ComponentReference{ *objectID, referencedType };
	}
	else { return value; }
}

template <typename Base>
template <typename Value>
std::optional<Value> TypeRegistry<Base>::FromStoredValue(const FieldStoredType<Value>& stored, Base& target)
{
	if (!IsFiniteFieldValue(stored)) { return std::nullopt; }

	if constexpr (IsAssetPointer<Value>)
	{
		// 다른 에셋 타입의 참조면 되돌릴 수 없으므로 거부한다. 같은 타입이면 static_pointer_cast가 안전하다.
		if (stored.GetType() != std::type_index(typeid(typename Value::element_type))) { return std::nullopt; }
		return std::static_pointer_cast<typename Value::element_type>(stored.GetAsset());
	}
	else if constexpr (IsComponentPointer<Value>)
	{
		static_assert(std::is_same_v<Base, Component>, "Component pointer fields are only supported for Component types.");

		using Referenced = std::remove_cv_t<std::remove_pointer_t<Value>>;
		if (stored.componentType != std::type_index(typeid(Referenced))) { return std::nullopt; }

		// 무효 ID는 "가리키지 않음"이라는 정상 값이므로 nullptr를 담아 돌려준다. 비어 있는 optional(실패)과 다르다.
		if (!stored.objectID.IsValid()) { return Value{ nullptr }; }

		// target의 World에서 다시 찾는다. 찾았다면 isInstance를 통과했으므로 static_cast가 안전하다.
		Component* found = FindReferencedComponent(target, stored);
		if (found == nullptr) { return std::nullopt; }
		return static_cast<Value>(found);
	}
	else { return stored; }
}

template <typename Base>
template <typename Value>
std::optional<FieldValue> TypeRegistry<Base>::StoreFieldValue(const Value& value, const Base& source)
{
	if constexpr (IsFieldVector<Value>)
	{
		using Element = typename FieldElementOf<Value>::Type;
		// 원소마다 값 하나 변환을 다시 쓴다. 하나라도 담을 수 없으면 목록 전체를 담지 않는다.
		FieldList list;
		list.elements.reserve(value.size());
		for (const Element& element : value)
		{
			std::optional<FieldStoredType<Element>> stored = ToStoredValue<Element>(element, &source);
			if (!stored.has_value()) { return std::nullopt; }
			list.elements.push_back(FieldScalar(std::move(*stored)));
		}
		return FieldValue(std::move(list));
	}
	else
	{
		std::optional<FieldStoredType<Value>> stored = ToStoredValue<Value>(value, &source);
		if (!stored.has_value()) { return std::nullopt; }
		return FieldValue(std::move(*stored));
	}
}

template <typename Base>
template <typename Value>
std::optional<Value> TypeRegistry<Base>::LoadFieldValue(const FieldValue& value, Base& target)
{
	if constexpr (IsFieldVector<Value>)
	{
		using Element = typename FieldElementOf<Value>::Type;
		const FieldList* list = std::get_if<FieldList>(&value);
		if (list == nullptr) { return std::nullopt; }

		// 목록은 원소를 모두 되돌린 뒤에만 돌려준다. 하나라도 실패하면 비어 있는 optional이다.
		Value elements;
		elements.reserve(list->elements.size());
		for (const FieldScalar& scalar : list->elements)
		{
			const FieldStoredType<Element>* typedElement = std::get_if<FieldStoredType<Element>>(&scalar);
			if (typedElement == nullptr) { return std::nullopt; }

			std::optional<Element> convertedElement = FromStoredValue<Element>(*typedElement, target);
			if (!convertedElement.has_value()) { return std::nullopt; }
			elements.push_back(std::move(*convertedElement));
		}
		return elements;
	}
	else
	{
		const FieldStoredType<Value>* typed = std::get_if<FieldStoredType<Value>>(&value);
		if (typed == nullptr) { return std::nullopt; }
		return FromStoredValue<Value>(*typed, target);
	}
}
