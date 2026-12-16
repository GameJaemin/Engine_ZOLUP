#include "Component.h"

#include "GameObject.h"
#include "World.h"

Component::Component()
{
	primaryTick.target = this;
}

Component::~Component() = default;

GameObject* Component::GetGameObject()
{
	return gameObject;
}

const GameObject* Component::GetGameObject() const
{
	return gameObject;
}

void Component::SetGameObject(GameObject* targetGameObject)
{
	gameObject = targetGameObject;
}

void Component::OnRegister()
{

}

bool Component::IsOwnerActive() const
{
	return gameObject != nullptr && gameObject->IsActiveInHierarchy();
}

bool Component::IsOwnerVisible() const
{
	return gameObject != nullptr && gameObject->IsVisibleInHierarchy();
}

void Component::BeginPlay()
{
	hasBegunPlay = true;
	gameObject->GetWorld().RegisterTickFunction(primaryTick);
}

void Component::EndPlay()
{
	gameObject->GetWorld().UnregisterTickFunction(primaryTick);
	hasBegunPlay = false;
}

void Component::Tick(float)
{

}

std::weak_ptr<const void> Component::GetAliveFlag() const
{
	return aliveFlag;
}
