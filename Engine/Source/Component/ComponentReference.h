#pragma once

#include "Component/Component.h"
#include "ObjectID.h"

#include <optional>
#include <type_traits>
#include <typeindex>
#include <typeinfo>

/**
 * 다른 객체의 컴포넌트를 가리키는 참조다. 주소 대신 소유 객체의 ID와 컴포넌트 타입으로 담아 다른 World에서도 다시 찾을 수 있다.
 * 같은 객체에 같은 타입 컴포넌트가 하나라는 규칙에 기댄다. objectID가 무효면 가리키지 않는 상태다.
 */
struct ComponentReference
{
	ObjectID objectID;
	std::type_index componentType = typeid(void);
};

// Value가 컴포넌트 포인터(const 여부 무관)면 true다. 이런 getter와 setter는 ComponentReference로 감싸 등록한다.
template <typename Value>
inline constexpr bool IsComponentPointer = std::is_pointer_v<Value>
	&& std::is_base_of_v<Component, std::remove_cv_t<std::remove_pointer_t<Value>>>;

/**
 * source의 컴포넌트 참조로 referenced를 담을 수 있으면 true를 반환한다.
 * referenced가 source와 같은 World에 등록되어 있고 삭제 예정이 아닌 객체에 붙어 있어야 한다. 둘 중 하나라도 객체에 붙어 있지 않으면 false다.
 */
bool CanReferenceComponent(const Component& source, const Component& referenced);

/** referenced가 CanReferenceComponent(*source, referenced)를 통과하면 그 소유 객체의 ID를 반환한다. source가 nullptr이거나 통과하지 못하면 비어 있다. */
std::optional<ObjectID> FindReferenceObjectID(const Component* source, const Component& referenced);

/**
 * target이 속한 World에서 reference가 가리키는 객체를 찾고, 그 객체에서 componentType이거나 그 파생인 컴포넌트를 찾는다.
 * target이 객체에 붙어 있지 않거나, 객체나 컴포넌트가 없거나, componentType이 컴포넌트 등록부에 없으면 nullptr를 반환한다.
 */
Component* FindReferencedComponent(Component& target, const ComponentReference& reference);
