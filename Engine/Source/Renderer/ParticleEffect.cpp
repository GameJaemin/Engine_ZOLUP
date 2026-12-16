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

	bool IsUnitScalar(float value)
	{
		return IsFiniteNonNegative(value) && value <= 1.0f;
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
	if (!IsFiniteNonNegative(settings.sizeGrowDuration) || settings.sizeGrowDuration >= settings.lifeMin || settings.sizeGrowDuration >= settings.lifeMax) { return "sizeGrowDuration"; }
	if (!IsFiniteVector(settings.acceleration)) { return "acceleration"; }
	if (!IsFiniteNonNegative(settings.drag)) { return "drag"; }
	if (!IsFiniteNonNegative(settings.horizontalTurbulenceAcceleration)) { return "horizontalTurbulenceAcceleration"; }
	if (!IsUnitColor(settings.startColor)) { return "startColor"; }
	if (!IsUnitColor(settings.endColor)) { return "endColor"; }
	if (!IsFiniteNonNegative(settings.brightness)) { return "brightness"; }
	if (!IsUnitScalar(settings.brightnessScaleMin)) { return "brightnessScaleMin"; }
	if (!IsUnitScalar(settings.brightnessScaleMax)) { return "brightnessScaleMax"; }
	if (!IsFiniteNonNegative(settings.streakSpeedScaleMin)) { return "streakSpeedScaleMin"; }
	if (!IsFiniteNonNegative(settings.streakSpeedScaleMax)) { return "streakSpeedScaleMax"; }
	if (!IsUnitScalar(settings.streakTaperStart)) { return "streakTaperStart"; }
	if (!IsFiniteNonNegative(settings.streakRevealDuration)) { return "streakRevealDuration"; }
	if (settings.renderMode == ParticleRenderMode::StretchedBillboard && settings.emitMode != ParticleEmitMode::Pulse)
	{
		if (settings.streakRevealDuration >= settings.lifeMin || settings.streakRevealDuration >= settings.lifeMax) { return "streakRevealDuration"; }
	}
	if (settings.burstCountMin < 1 || settings.burstCountMin > MaxParticleCount) { return "burstCountMin"; }
	if (settings.burstCountMax < settings.burstCountMin || settings.burstCountMax > MaxParticleCount) { return "burstCountMax"; }
	if (!IsFinitePositive(settings.burstIntervalMin)) { return "burstIntervalMin"; }
	if (!IsFinitePositive(settings.burstIntervalMax)) { return "burstIntervalMax"; }
	if (settings.strongBurstCount < 0 || settings.strongBurstCount > MaxParticleCount) { return "strongBurstCount"; }
	const bool isBurst = settings.emitMode == ParticleEmitMode::Burst;
	if (settings.linkedBurstCount < 0 || settings.linkedBurstCount > MaxParticleCount || (settings.linkedBurstCount > 0 && !isBurst)) { return "linkedBurstCount"; }
	if (settings.linkedStrongBurstCount < 0 || settings.linkedStrongBurstCount > MaxParticleCount || (settings.linkedStrongBurstCount > 0 && !isBurst)) { return "linkedStrongBurstCount"; }
	if (!IsFiniteNonNegative(settings.linkedBurstBrightness)) { return "linkedBurstBrightness"; }
	if (!IsFiniteNonNegative(settings.burstPointSeparation)) { return "burstPointSeparation"; }
	if (settings.burstWaveCount < 1 || settings.burstWaveCount > MaxParticleCount) { return "burstWaveCount"; }
	if (settings.atlasColumns < 1 || settings.atlasColumns > MaxParticleAtlasDivisions) { return "atlasColumns"; }
	if (settings.atlasRows < 1 || settings.atlasRows > MaxParticleAtlasDivisions) { return "atlasRows"; }
	if (!IsFiniteNonNegative(settings.burstWaveIntervalMin)) { return "burstWaveIntervalMin"; }
	if (!IsFiniteNonNegative(settings.burstWaveIntervalMax)) { return "burstWaveIntervalMax"; }
	if (!IsFiniteNonNegative(settings.burstWaveSpread)) { return "burstWaveSpread"; }
	if (!IsFiniteNonNegative(settings.burstHorizontalSpeedMax)) { return "burstHorizontalSpeedMax"; }
	if (!IsFinitePositive(settings.pulseDuration)) { return "pulseDuration"; }
	if (!IsFiniteNonNegative(settings.pulseIdleSize)) { return "pulseIdleSize"; }
	if (!IsFiniteNonNegative(settings.pulseIdleBrightness)) { return "pulseIdleBrightness"; }
	if (!IsFiniteNonNegative(settings.pulseStrongSize)) { return "pulseStrongSize"; }
	if (!IsFiniteNonNegative(settings.pulseAtlasFramesPerSecond)) { return "pulseAtlasFramesPerSecond"; }
	if (!IsUnitColor(settings.flashColor)) { return "flashColor"; }
	if (!IsFiniteNonNegative(settings.flashIntensity)) { return "flashIntensity"; }
	if (!IsFiniteNonNegative(settings.flashRange)) { return "flashRange"; }
	if (!IsFiniteNonNegative(settings.flashDuration)) { return "flashDuration"; }
	if (!IsFiniteNonNegative(settings.strongFlashMultiplier)) { return "strongFlashMultiplier"; }
	return std::nullopt;
}
