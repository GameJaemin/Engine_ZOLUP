#include "LureMotionTests.h"

#include "ContentScene.h"
#include "GameplaySpace.h"
#include "LureMotion.h"
#include "PrototypeTypes.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace
{
	void Require(bool ok, const char* text)
	{
		std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", text);
		std::fflush(stdout);
		if (!ok) { throw std::runtime_error(text); }
	}

	// Open floor with one wall: the plane x = 100 (box from x 100 to 120).
	GameplaySpace Room()
	{
		GameplaySpace space;
		space.baseGroundEnabled = false;
		space.halfWidth = 2000;
		space.halfDepth = 2000;
		space.obstacles = { { { 100, 0, -1000 }, { 120, 300, 1000 }, true, false, 0, true, false } };
		return space;
	}
	Vector3 Heading(float degreesFromWallNormal)
	{
		// The wall normal points -x; 0 degrees walks straight into the wall.
		const float r = degreesFromWallNormal * 0.01745329252f;
		return { std::cos(r), 0, std::sin(r) };
	}
}

void RunLureMotionTests()
{
	{
		ContentItem item;
		LureDefaults defaults{ 10, 50, 4500 };
		LureTuning t = LureMotion::Resolve(item, defaults);
		Require(t.soundStart == 0 && t.soundEnd == 10 && t.speed == 50 && t.distance == 500 && t.radius == 4500,
			"lure fields at -1 keep the map rules (sound 0~10s, 50 cm/s, 500 cm, 4500 cm)");
		item.lureSoundStart = 2; item.lureSoundEnd = 6; item.lureTravelDistance = 300; item.lureNoiseRadius = 800; item.lureMoveSpeed = 100;
		t = LureMotion::Resolve(item, defaults);
		Require(t.soundStart == 2 && t.soundEnd == 6 && t.distance == 300 && t.speed == 100 && t.radius == 800 && t.MoveSeconds() == 3 && t.ActiveSeconds() == 6,
			"per-lure sound start/end, distance, speed and noise radius");
		Require(!t.Sounding(1.9f) && t.Sounding(2) && t.Sounding(5.9f) && !t.Sounding(6), "lure sound plays only between its start and end");
		item.lureSoundStart = 9;
		Require(LureMotion::Resolve(item, defaults).soundStart == 6, "sound start never passes sound end");
	}
	const GameplaySpace space = Room();
	const Vector3 start{ 60, 0, 0 }; // 40 cm from the wall face, radius 15
	{
		const Vector3 end = LureMotion::Move(space, start, Heading(0) * 200, 10);
		Require(end.x < 86 && std::abs(end.z) < 0.01f, "head-on (90 degrees to the wall): stops at the wall without sliding");
	}
	{
		const Vector3 end = LureMotion::Move(space, start, Heading(5) * 200, 10);
		// Only the approach (25 cm at 5 degrees) moves it sideways.
		Require(end.x < 86 && std::abs(end.z) < 3, "inside the wall stop angle: stays at the wall");
	}
	{
		// 45 degrees: after reaching the wall the remaining push slides at sin(45) along it.
		const Vector3 end = LureMotion::Move(space, start, Heading(45) * 200, 10);
		Require(end.x < 86 && end.z > 120 && end.z < 200 * 0.7072f + 1, "45 degrees: slides along the wall toward the larger side");
		const Vector3 shallow = LureMotion::Move(space, start, Heading(70) * 200, 10);
		Require(shallow.z > end.z, "a shallower angle keeps more of its push along the wall");
		const Vector3 other = LureMotion::Move(space, start, Heading(-45) * 200, 10);
		Require(std::abs(other.z + end.z) < 0.5f, "the slide goes to the side the lure leans toward");
	}
	{
		LureTuning t;
		t.distance = 300;
		t.speed = 50;
		const auto path = LureMotion::PredictPath(space, start, Heading(45), t);
		Require(path.size() > 2 && path.back().x < 86 && path.back().z > 100, "predicted path bends along the wall");
		const auto blocked = LureMotion::PredictPath(space, start, Heading(0), t);
		Require(blocked.back().x < 86 && std::abs(blocked.back().z) < 0.01f, "predicted path ends at a head-on wall");
		const auto open = LureMotion::PredictPath(space, start, Vector3{ -1, 0, 0 }, t);
		Require(std::abs(PrototypeMath::Distance(open.front(), open.back()) - 300) < 1, "open floor: the path is the travel distance");
	}
}
