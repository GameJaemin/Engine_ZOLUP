#pragma once

#include "Reflection/FieldValue.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

// 속성 하나를 getter와 setter로 만드는 부분이다. 등록부(TypeRegistry)와 상관없이 값 구조체의 속성 목록에도 쓴다.

/** Base 계열 타입의 속성 하나의 이름, 읽기와 쓰기 함수 및 표시 정보다. 이 속성을 담은 TypeInfo나 속성 목록이 소유한다. */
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

namespace FieldInfoInternal
{
	/**
	 * 객체 쪽 값 하나를 속성 표에 담을 값으로 바꾼다. source는 이 값을 가진 객체이며 nullptr이 아닌 컴포넌트 참조를 담을 때만 쓴다.
	 * 컴포넌트 참조가 CanReferenceComponent를 통과하지 못하면(source가 nullptr인 경우 포함) 비어 있는 optional을 반환한다.
	 */
	template <typename Value, typename Base>
	std::optional<FieldStoredType<Value>> ToStoredValue(const Value& value, const Base* source)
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

	/**
	 * 속성 표의 값 하나를 객체 쪽 값으로 되돌린다. target은 컴포넌트 참조를 찾을 World를 정한다.
	 * 유한하지 않은 수가 있거나, 다른 타입의 참조이거나, 참조한 컴포넌트를 찾지 못하면 비어 있는 optional을 반환한다.
	 */
	template <typename Value, typename Base>
	std::optional<Value> FromStoredValue(const FieldStoredType<Value>& stored, Base& target)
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

	/** 객체 쪽 값(목록 포함)을 속성 표의 값으로 담는다. 원소 하나라도 담을 수 없으면 비어 있는 optional을 반환한다. */
	template <typename Value, typename Base>
	std::optional<FieldValue> StoreFieldValue(const Value& value, const Base& source)
	{
		if constexpr (IsFieldVector<Value>)
		{
			using Element = typename FieldElementOf<Value>::Type;
			// 원소마다 값 하나 변환을 다시 쓴다. 하나라도 담을 수 없으면 목록 전체를 담지 않는다.
			FieldList list;
			list.elements.reserve(value.size());
			for (const Element& element : value)
			{
				std::optional<FieldStoredType<Element>> stored = ToStoredValue<Element, Base>(element, &source);
				if (!stored.has_value()) { return std::nullopt; }
				list.elements.push_back(FieldScalar(std::move(*stored)));
			}
			return FieldValue(std::move(list));
		}
		else
		{
			std::optional<FieldStoredType<Value>> stored = ToStoredValue<Value, Base>(value, &source);
			if (!stored.has_value()) { return std::nullopt; }
			return FieldValue(std::move(*stored));
		}
	}

	/** StoreFieldValue의 반대 방향이다. value의 타입이 다르거나 원소 하나라도 되돌릴 수 없으면 비어 있는 optional을 반환한다. */
	template <typename Value, typename Base>
	std::optional<Value> LoadFieldValue(const FieldValue& value, Base& target)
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

				std::optional<Element> convertedElement = FromStoredValue<Element, Base>(*typedElement, target);
				if (!convertedElement.has_value()) { return std::nullopt; }
				elements.push_back(std::move(*convertedElement));
			}
			return elements;
		}
		else
		{
			const FieldStoredType<Value>* typed = std::get_if<FieldStoredType<Value>>(&value);
			if (typed == nullptr) { return std::nullopt; }
			return FromStoredValue<Value, Base>(*typed, target);
		}
	}
}

/**
 * T의 속성 fieldName을 getter와 setter로 만든다. T는 Base이거나 Base의 파생 타입이다.
 * setter는 getter의 값 타입을 받고 void 또는 bool(성공 여부)을 반환해야 한다. display와 isTransient는 FieldInfo의 계약을 따른다.
 */
template <typename Base, typename T, typename Getter, typename Setter>
FieldInfo<Base> MakeFieldInfo(std::string_view fieldName, Getter getter, Setter setter, FieldDisplay display = {}, bool isTransient = false)
{
	static_assert(std::is_base_of_v<Base, T>, "T must be Base or derive from Base.");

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
		field.elementPrototype = FieldScalar(*FieldInfoInternal::ToStoredValue<Element, Base>(Element{}, nullptr));
	}
	else
	{
		// 기본값의 참조는 nullptr라 담을 객체가 필요 없고 항상 성공한다.
		field.valuePrototype = FieldValue(*FieldInfoInternal::ToStoredValue<Value, Base>(Value{}, nullptr));
	}

	// T 이상의 타입에만 쓰이므로 넘어온 object는 실제로 T이거나 T의 파생이다.
	field.get = [getter](const Base& object) -> std::optional<FieldValue>
	{
		return FieldInfoInternal::StoreFieldValue<Value, Base>(std::invoke(getter, static_cast<const T&>(object)), object);
	};
	field.set = [setter](Base& object, const FieldValue& value)
	{
		// 되돌리지 못하면 객체를 바꾸지 않는다.
		std::optional<Value> converted = FieldInfoInternal::LoadFieldValue<Value, Base>(value, object);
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
	return field;
}

/** field의 visibleWhen이 없거나, target이 field가 아닌 int 또는 bool 속성이고 값이 하나 이상이면 true를 반환한다. target은 조건 이름으로 찾은 속성이며 없으면 nullptr이다. */
template <typename Base>
bool IsValidFieldCondition(const FieldInfo<Base>& field, const FieldInfo<Base>* target)
{
	if (!field.display.visibleWhen.has_value()) { return true; }
	const bool isChoice = target != nullptr
		&& (std::holds_alternative<int>(target->valuePrototype) || std::holds_alternative<bool>(target->valuePrototype));
	return isChoice && target != &field && !field.display.visibleWhen->values.empty();
}
