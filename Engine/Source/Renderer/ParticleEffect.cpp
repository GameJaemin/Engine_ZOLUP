#include "Renderer/ParticleEffect.h"

#include <cmath>

namespace
{
	bool IsFiniteNonNegative(float value)
	{
		return std::isfinite(value) && value >= 0.0f;
	}

	bool IsFiniteVector(const Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	bool IsFiniteNonNegativeVector(const Vector3& value)
	{
		return IsFiniteNonNegative(value.x) && IsFiniteNonNegative(value.y) && IsFiniteNonNegative(value.z);
	}

	bool IsUnitColor(const Vector3& value)
	{
		return IsFiniteNonNegativeVector(value) && value.x <= 1.0f && value.y <= 1.0f && value.z <= 1.0f;
	}

	bool IsFinitePositive(float value)
	{
		return std::isfinite(value) && value > 0.0f;
	}
}

std::optional<std::string_view> FindInvalidParticleField(const ParticleSettings& settings)
{
	if (settings.maxParticles < 1 || settings.maxParticles > MaxParticleCount) { return "maxParticles"; }
	if (!IsFiniteNonNegative(settings.coneAngleDegrees) || settings.coneAngleDegrees > 180.0f) { return "coneAngle"; }
	if (!IsFiniteNonNegativeVector(settings.shapeSize)) { return "shapeSize"; }
	if (!IsFiniteNonNegative(settings.speedMin)) { return "speedMin"; }
	if (!IsFiniteNonNegative(settings.speedMax)) { return "speedMax"; }
	if (!IsFinitePositive(settings.lifeMin)) { return "lifeMin"; }
	if (!IsFinitePositive(settings.lifeMax)) { return "lifeMax"; }
	if (!IsFiniteNonNegative(settings.sizeMin)) { return "sizeMin"; }
	if (!IsFiniteNonNegative(settings.sizeMax)) { return "sizeMax"; }
	if (!IsFiniteNonNegative(settings.sizeEnd)) { return "sizeEnd"; }
	if (!IsFiniteVector(settings.acceleration)) { return "acceleration"; }
	if (!IsFiniteNonNegative(settings.drag)) { return "drag"; }
	if (!IsUnitColor(settings.startColor)) { return "startColor"; }
	if (!IsUnitColor(settings.endColor)) { return "endColor"; }
	if (!IsFiniteNonNegative(settings.brightness)) { return "brightness"; }
	if (settings.burstCount < 1 || settings.burstCount > MaxParticleCount) { return "burstCount"; }
	if (!IsFinitePositive(settings.burstIntervalMin)) { return "burstIntervalMin"; }
	if (!IsFinitePositive(settings.burstIntervalMax)) { return "burstIntervalMax"; }
	if (!IsUnitColor(settings.flashColor)) { return "flashColor"; }
	if (!IsFiniteNonNegative(settings.flashIntensity)) { return "flashIntensity"; }
	if (!IsFiniteNonNegative(settings.flashRange)) { return "flashRange"; }
	if (!IsFiniteNonNegative(settings.flashDuration)) { return "flashDuration"; }
	return std::nullopt;
}
