#include "ComponentFloatField.h"

#include "Component.h"
#include "GameObject.h"
#include "Reflection/TypeRegistry.h"

#include <memory>
#include <utility>
#include <variant>

ComponentFloatFieldError FindComponentFloatField(std::string_view typeName, std::string_view fieldName, ComponentFloatField& outField)
{
	const TypeInfo<Component>* type = TypeRegistry<Component>::Get().FindByName(typeName);
	if (type == nullptr) { return ComponentFloatFieldError::UnknownComponentType; }

	const FieldInfo<Component>* field = TypeRegistry<Component>::FindField(*type, fieldName);
	if (field == nullptr || !std::holds_alternative<float>(field->valuePrototype)) { return ComponentFloatFieldError::NoFloatField; }

	outField = { type, field };
	return ComponentFloatFieldError::None;
}

Component* FindComponentOfType(GameObject& owner, const TypeInfo<Component>& type, const Component* skip)
{
	for (const std::unique_ptr<Component>& component : owner.GetComponents())
	{
		if (component.get() != skip && type.isInstance(*component)) { return component.get(); }
	}
	return nullptr;
}

bool SetComponentFloatField(Component& target, const FieldInfo<Component>& field, float value)
{
	// float로 정확히 담기게 대안 타입을 지정한다. 지정하지 않으면 bool이나 int 대안과 변환 후보가 겹칠 수 있다.
	const FieldValue fieldValue(std::in_place_type<float>, value);
	return field.set(target, fieldValue);
}
