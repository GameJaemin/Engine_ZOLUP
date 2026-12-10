#include "LureMotion.h"

#include "ContentScene.h"
#include "GameplaySpace.h"
#include "PrototypeTypes.h"

#include <algorithm>
#include <cmath>

namespace LureMotion
{
	LureTuning Resolve(const ContentItem& item, const LureDefaults& defaults)
	{
		LureTuning t;
		const float duration = item.lureSoundEnd >= 0.0f ? item.lureSoundEnd : defaults.duration;
		t.soundEnd = (std::max)(0.0f, duration);
		t.soundStart = std::clamp(item.lureSoundStart, 0.0f, t.soundEnd);
		t.speed = (std::max)(0.0f, item.lureMoveSpeed >= 0.0f ? item.lureMoveSpeed : defaults.speed);
		// Without its own distance the lure walks for the whole sound, as before.
		t.distance = (std::max)(0.0f, item.lureTravelDistance >= 0.0f ? item.lureTravelDistance : t.speed * defaults.duration);
		t.radius = (std::max)(0.0f, item.lureNoiseRadius >= 0.0f ? item.lureNoiseRadius : defaults.radius);
		t.wallStopAngle = std::clamp(item.lureWallStopAngle, 0.0f, 89.0f);
		t.soundInterval = std::clamp(item.lureSoundInterval, 0.05f, 60.0f);
		return t;
	}

	namespace
	{
		// Same floor following as GameplaySpace::Move: no support = no step.
		bool Settle(const GameplaySpace& space, Vector3& point, float previousHeight)
		{
			if (space.groundPatches.empty()) { return true; }
			const auto ground = space.GroundHeight(point, previousHeight);
			if (!ground) { return false; }
			point.y = *ground;
			return true;
		}
		bool Free(const GameplaySpace& space, Vector3 point, float previousHeight)
		{
			return Settle(space, point, previousHeight) && space.IsFree(point, Radius, Height);
		}
	}

	Vector3 Move(const GameplaySpace& space, const Vector3& position, const Vector3& displacement, float wallStopAngle)
	{
		const Vector3 flat{ displacement.x, 0.0f, displacement.z };
		const float length = PrototypeMath::Length(flat);
		if (length <= 0.0001f) { return position; }
		const Vector3 direction = flat / length;
		const float stopSine = std::sin(std::clamp(wallStopAngle, 0.0f, 89.0f) * 0.01745329252f);
		const int count = (std::max)(1, static_cast<int>(std::ceil(length / (Radius * 0.4f))));
		const float stepLength = length / static_cast<float>(count);
		Vector3 at = position;
		for (int index = 0; index < count; ++index)
		{
			Vector3 desired = at + direction * stepLength;
			if (Settle(space, desired, at.y) && space.IsFree(desired, Radius, Height))
			{
				at = desired;
				continue;
			}
			// Blocked: walls are axis-aligned boxes. Find which axis holds it back.
			const bool xBlocked = !Free(space, { desired.x, at.y, at.z }, at.y);
			const bool zBlocked = !Free(space, { at.x, at.y, desired.z }, at.y);
			Vector3 along;
			if (xBlocked && !zBlocked) { along = { 0.0f, 0.0f, direction.z }; }
			else if (zBlocked && !xBlocked) { along = { direction.x, 0.0f, 0.0f }; }
			else if (!xBlocked && !zBlocked)
			{
				// Only the diagonal hits a box corner: keep the larger component.
				along = std::abs(direction.x) >= std::abs(direction.z) ? Vector3{ direction.x, 0.0f, 0.0f } : Vector3{ 0.0f, 0.0f, direction.z };
			}
			else { break; } // inside a corner
			// |along| = sin(angle from the wall normal). Head-on (90 degrees to the wall) stops it.
			if (PrototypeMath::Length(along) <= stopSine) { break; }
			Vector3 slid = at + along * stepLength;
			if (!Settle(space, slid, at.y) || !space.IsFree(slid, Radius, Height)) { break; }
			at = slid;
		}
		return at;
	}

	std::vector<Vector3> PredictPath(const GameplaySpace& space, const Vector3& start, const Vector3& direction, const LureTuning& tuning,
		float sampleSpacing)
	{
		std::vector<Vector3> path{ start };
		Vector3 flat{ direction.x, 0.0f, direction.z };
		const float length = PrototypeMath::Length(flat);
		if (length <= 0.0001f || tuning.distance <= 0.0f || tuning.speed <= 0.0f) { return path; }
		flat = flat / length;
		const float spacing = (std::max)(1.0f, sampleSpacing);
		const int count = (std::max)(1, static_cast<int>(std::ceil(tuning.distance / spacing)));
		const float step = tuning.distance / static_cast<float>(count);
		Vector3 at = start;
		for (int index = 0; index < count; ++index)
		{
			const Vector3 next = Move(space, at, flat * step, tuning.wallStopAngle);
			if (PrototypeMath::Distance(next, at) < 0.01f) { break; } // stopped against a wall
			at = next;
			path.push_back(at);
		}
		return path;
	}
}
