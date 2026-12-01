#include "Component.h"

Component::Component()
{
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

void Component::BeginPlay()
{
	hasBegunPlay = true;
}

void Component::EndPlay()
{
	hasBegunPlay = false;
}

void Component::Tick(float)
{

}
