#include "HearingComponent.h"
#include "GameplaySpace.h"

void HearingComponent::Emit(const Vector3& position, float radius, SoundKind kind, bool player, int floor,
	bool crossFloor, bool ignoreRadius, int priority, std::optional<StitchState> reaction)
{
	if (radius <= 0.0f && !ignoreRadius) { return; }
	stimuli.push_back({ position, radius, kind, floor, player, ++sequence, crossFloor, ignoreRadius, priority, reaction });
}

std::optional<SoundStimulus> HearingComponent::Hear(const Vector3& listener, int floor) const
{
	std::optional<SoundStimulus> selected;
	for (const SoundStimulus& stimulus : stimuli)
	{
		if ((!stimulus.crossFloor && stimulus.floor != floor) || (!stimulus.ignoreRadius && PrototypeMath::Distance(listener, stimulus.position) > stimulus.radius)) { continue; }
		if (soundSpace && stimulus.kind != SoundKind::Lure && stimulus.kind != SoundKind::Forced)
		{
			bool blocked = false;
			const Vector3 from = stimulus.position + Vector3{0, 100, 0};
			const Vector3 to = listener + Vector3{0, 100, 0};
			for (const PrototypeObstacle& obstacle : soundSpace->obstacles)
			{
				if (!obstacle.enabled || !obstacle.blocksSound || obstacle.groundOnly || obstacle.passHeight > 0) { continue; }
				float enter = 0, leave = 1;
				for (int axis = 0; axis < 3; ++axis)
				{
					const float a = axis == 0 ? from.x : axis == 1 ? from.y : from.z;
					const float b = axis == 0 ? to.x : axis == 1 ? to.y : to.z;
					const float low = axis == 0 ? obstacle.minimum.x : axis == 1 ? obstacle.minimum.y : obstacle.minimum.z;
					const float high = axis == 0 ? obstacle.maximum.x : axis == 1 ? obstacle.maximum.y : obstacle.maximum.z;
					if (std::abs(b - a) < .001f) { if (a < low || a > high) { leave = -1; } continue; }
					float near = (low - a) / (b - a), far = (high - a) / (b - a);
					if (near > far) { std::swap(near, far); }
					enter = (std::max)(enter, near); leave = (std::min)(leave, far);
				}
				if (enter <= leave && leave > .001f && enter < .999f) { blocked = true; break; }
			}
			if (blocked) { continue; }
		}
		if (!selected || Rank(stimulus, soundSpace != nullptr) > Rank(*selected, soundSpace != nullptr) || (Rank(stimulus, soundSpace != nullptr) == Rank(*selected, soundSpace != nullptr) && (stimulus.priority > selected->priority || (stimulus.priority == selected->priority && stimulus.sequence > selected->sequence)))) { selected = stimulus; }
	}
	return selected;
}

float HearingComponent::FootRadius(float speed, float maximumSpeed, const PrototypeConfig* tuning)
{
	if (speed < 1.0f) { return 0.0f; }
	const float t = std::clamp(speed / maximumSpeed, 0.0f, 1.0f);
	return tuning?tuning->footRadiusMinimum+(tuning->footRadiusMaximum-tuning->footRadiusMinimum)*std::pow(t,tuning->soundCurveExponent):50.0f+358.0f*t*t;
}
