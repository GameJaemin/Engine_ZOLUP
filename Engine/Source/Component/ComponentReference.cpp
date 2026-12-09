#include "ComponentReference.h"

#include "GameObject.h"
#include "Reflection/TypeRegistry.h"
#include "World.h"

bool CanReferenceComponent(const Component& source, const Component& referenced)
{
	const GameObject* sourceOwner = source.GetGameObject();
	const GameObject* referencedOwner = referenced.GetGameObject();
	if (sourceOwner == nullptr || referencedOwner == nullptr) { return false; }

	// source의 World에서 같은 ID로 찾은 객체가 바로 그 객체여야 한다.
	// 다른 World의 객체, 등록되지 않은 객체(무효 ID) 및 삭제 예정 객체(FindGameObject가 찾지 않음)가 여기서 걸러진다.
	return sourceOwner->GetWorld().FindGameObject(referencedOwner->GetObjectID()) == referencedOwner;
}

std::optional<ObjectID> FindReferenceObjectID(const Component* source, const Component& referenced)
{
	if (source == nullptr || !CanReferenceComponent(*source, referenced)) { return std::nullopt; }

	// CanReferenceComponent를 통과했으므로 소유 객체가 있다.
	return referenced.GetGameObject()->GetObjectID();
}

Component* FindReferencedComponent(Component& target, const ComponentReference& reference)
{
	GameObject* targetOwner = target.GetGameObject();
	if (targetOwner == nullptr || !reference.objectID.IsValid()) { return nullptr; }

	// 값을 쓸 컴포넌트와 같은 World에서 찾는다. Play World에 쓰면 Play World의 객체를 찾는다.
	GameObject* referencedOwner = targetOwner->GetWorld().FindGameObject(reference.objectID);
	if (referencedOwner == nullptr) { return nullptr; }

	// 타입 검사는 등록 정보의 isInstance(dynamic_cast)로 해 GetComponent<T>와 같은 기준을 쓴다.
	const TypeInfo<Component>* referencedType = TypeRegistry<Component>::Get().FindByType(reference.componentType);
	if (referencedType == nullptr) { return nullptr; }

	for (const std::unique_ptr<Component>& candidate : referencedOwner->GetComponents())
	{
		if (referencedType->isInstance(*candidate)) { return candidate.get(); }
	}
	return nullptr;
}
