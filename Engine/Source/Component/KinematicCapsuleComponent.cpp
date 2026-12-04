#include "KinematicCapsuleComponent.h"

#include <cmath>
#include <optional>

bool KinematicCapsuleComponent::Move(const Vector3& velocityCmPerSecond, float deltaTime)
{
	const std::optional<PhysicsMoveResult> result = MoveKinematicBody(velocityCmPerSecond, deltaTime, PhysicsMoveSettings{
		.maxSlopeAngleDegrees = maxSlopeAngle,
		.maxStepHeightCm = maxStepHeight,
		.stickToFloorDistanceCm = stickToFloorDistance
	});
	if (!result.has_value()) { return false; }

	onGround = result->onGround;
	return true;
}

bool KinematicCapsuleComponent::SetMaxSlopeAngle(float degrees)
{
	if (!std::isfinite(degrees) || degrees < 0.0f || degrees > 90.0f) { return false; }

	maxSlopeAngle = degrees;
	return true;
}

bool KinematicCapsuleComponent::SetMaxStepHeight(float heightCm)
{
	if (!std::isfinite(heightCm) || heightCm < 0.0f) { return false; }

	maxStepHeight = heightCm;
	return true;
}

bool KinematicCapsuleComponent::SetStickToFloorDistance(float distanceCm)
{
	if (!std::isfinite(distanceCm) || distanceCm < 0.0f) { return false; }

	stickToFloorDistance = distanceCm;
	return true;
}
