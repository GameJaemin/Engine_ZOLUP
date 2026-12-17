#include "PointLightComponent.h"

#include "Component/TransformComponent.h"
#include "GameObject.h"

#include <cmath>

bool PointLightComponent::GetLightPosition(Vector3& outPosition) const
{
	const GameObject* owner = GetGameObject();
	if (owner == nullptr) { return false; }

	outPosition = owner->GetTransformComponent().GetWorldPosition();
	return true;
}

bool PointLightComponent::SetRange(float newRangeCm)
{
	if (!std::isfinite(newRangeCm) || newRangeCm <= 0.0f) { return false; }

	rangeCm = newRangeCm;
	return true;
}
