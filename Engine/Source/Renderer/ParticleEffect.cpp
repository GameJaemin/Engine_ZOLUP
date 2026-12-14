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
	if (settings.burstCountMin < 1 || settings.burstCountMin > MaxParticleCount) { return "burstCountMin"; }
	if (settings.burstCountMax < settings.burstCountMin || settings.burstCountMax > MaxParticleCount) { return "burstCountMax"; }
	if (!IsFinitePositive(settings.burstIntervalMin)) { return "burstIntervalMin"; }
	if (!IsFinitePositive(settings.burstIntervalMax)) { return "burstIntervalMax"; }
	if (settings.strongBurstCount < 0 || settings.strongBurstCount > MaxParticleCount) { return "strongBurstCount"; }
	const bool isBurst = settings.emitMode == ParticleEmitMode::Burst;
	if (settings.linkedBurstCount < 0 || settings.linkedBurstCount > MaxParticleCount || (settings.linkedBurstCount > 0 && !isBurst)) { return "linkedBurstCount"; }
	if (settings.linkedStrongBurstCount < 0 || settings.linkedStrongBurstCount > MaxParticleCount || (settings.linkedStrongBurstCount > 0 && !isBurst)) { return "linkedStrongBurstCount"; }
	if (!IsUnitColor(settings.flashColor)) { return "flashColor"; }
	if (!IsFiniteNonNegative(settings.flashIntensity)) { return "flashIntensity"; }
	if (!IsFiniteNonNegative(settings.flashRange)) { return "flashRange"; }
	if (!IsFiniteNonNegative(settings.flashDuration)) { return "flashDuration"; }
	if (!IsFiniteNonNegative(settings.strongFlashMultiplier)) { return "strongFlashMultiplier"; }
	return std::nullopt;
}
