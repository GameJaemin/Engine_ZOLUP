#include "RigidBodyComponent.h"

#include "Component/ColliderComponent.h"
#include "GameObject.h"

namespace
{
	/** 객체에서 동적 바디를 등록한 콜라이더를 찾는다. 없으면 nullptr다. */
	ColliderComponent* FindDynamicBodyCollider(const GameObject* owner)
	{
		if (owner == nullptr) { return nullptr; }

		for (const std::unique_ptr<Component>& component : owner->GetComponents())
		{
			auto* collider = dynamic_cast<ColliderComponent*>(component.get());
			if (collider != nullptr && collider->HasDynamicBody()) { return collider; }
		}
		return nullptr;
	}
}

bool RigidBodyComponent::HasDynamicBody() const
{
	return FindDynamicBodyCollider(GetGameObject()) != nullptr;
}

void RigidBodyComponent::UnregisterDynamicBody()
{
	ColliderComponent* collider = FindDynamicBodyCollider(GetGameObject());
	if (collider != nullptr) { collider->UnregisterStaticBody(); }
}
