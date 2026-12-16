#pragma once

#include <string_view>

class Component;
class GameObject;
template <typename Base> struct FieldInfo;
template <typename Base> struct TypeInfo;

/** 컴포넌트 타입 하나와 그 타입(부모 포함)에 등록된 실수 필드 하나다. 둘 다 등록부가 소유하며 프로그램이 끝날 때까지 유효하다. */
struct ComponentFloatField
{
	const TypeInfo<Component>* type = nullptr;
	const FieldInfo<Component>* field = nullptr;
};

/** FindComponentFloatField가 실패한 이유다. 경고 문구는 부르는 쪽이 정한다. */
enum class ComponentFloatFieldError
{
	None,
	// typeName으로 등록된 컴포넌트 타입이 없다.
	UnknownComponentType,
	// 그 타입과 부모 타입에 fieldName 이름의 실수 필드가 없다.
	NoFloatField
};

/** 등록부에서 typeName 타입과 그 타입의 실수 필드 fieldName을 찾는다. 실패하면 outField를 바꾸지 않는다. */
ComponentFloatFieldError FindComponentFloatField(std::string_view typeName, std::string_view fieldName, ComponentFloatField& outField);

/** owner에서 type이거나 그 파생 타입인 첫 컴포넌트를 찾는다. skip은 건너뛴다. 없으면 nullptr다. */
Component* FindComponentOfType(GameObject& owner, const TypeInfo<Component>& type, const Component* skip);

/** value를 target의 field에 넣는다. 값이 유한하지 않거나 setter가 거부하면 false다. */
bool SetComponentFloatField(Component& target, const FieldInfo<Component>& field, float value);
