#pragma once

#include "Core/Math/Vector3.h"

#include <vector>

class GameplaySpace;
struct ContentItem;

// Wind-up lure (doll / duck) timing and movement after it is put down.
// Values are per placed lure; a negative field on the item falls back to the
// map-wide GameRules value given in LureDefaults.
struct LureDefaults
{
	float duration = 10.0f;  // lureDuration: seconds the sound lasts
	float speed = 50.0f;     // lureSpeed: cm/s
	float distance = 500.0f; // lureDistance: cm walked (also the green path preview)
	float radius = 4500.0f;  // lureRadius: hearing radius cm
};

struct LureTuning
{
	float soundStart = 0.0f;  // seconds after release the sound starts
	float soundEnd = 10.0f;   // seconds after release the sound stops
	float distance = 500.0f;  // cm travelled at full speed
	float speed = 50.0f;      // cm/s
	float radius = 4500.0f;   // hearing radius cm
	float wallStopAngle = 10.0f; // degrees from head-on at which a wall stops it
	float soundInterval = 1.0f;  // seconds between sound plays
	float MoveSeconds() const { return speed > 0.0f ? distance / speed : 0.0f; }
	// The lure stays active while it walks or makes sound.
	float ActiveSeconds() const { return soundEnd > MoveSeconds() ? soundEnd : MoveSeconds(); }
	bool Sounding(float elapsed) const { return elapsed >= soundStart && elapsed < soundEnd; }
};

namespace LureMotion
{
	constexpr float Radius = 15.0f;
	constexpr float Height = 25.0f;

	LureTuning Resolve(const ContentItem& item, const LureDefaults& defaults);

	/**
	 * Moves the lure along displacement. Against a wall it slides along the wall
	 * with the part of its push that runs along the wall (|push| * sin of the
	 * angle from the wall normal), so a shallow angle keeps most speed. Within
	 * wallStopAngle of head-on it stays in place.
	 */
	Vector3 Move(const GameplaySpace& space, const Vector3& position, const Vector3& displacement, float wallStopAngle);

	/** Positions the lure passes through when released at start facing direction (first = start). */
	std::vector<Vector3> PredictPath(const GameplaySpace& space, const Vector3& start, const Vector3& direction, const LureTuning& tuning,
		float sampleSpacing = 10.0f);
}
