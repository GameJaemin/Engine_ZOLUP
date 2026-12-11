#pragma once

#include "Reflection/FieldInfo.h"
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

	/**
	 * 모든 속성의 display.visibleWhen이 같은 타입이나 부모의 다른 int 또는 bool 속성을 가리키고 값이 하나 이상인지 검사한다.
	 * 어긋난 조건마다 로그를 남기고 하나라도 있으면 false를 반환한다. 모든 타입 등록이 끝난 뒤 한 번 부른다.
	 */
	bool ValidateFieldConditions() const;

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
	return AddFieldInfo(std::type_index(typeid(T)), MakeFieldInfo<Base, T>(fieldName, std::move(getter), std::move(setter), std::move(display), isTransient));
}
