#include "BabyDollApplication.h"

#include "ContentSceneState.h"
#include "HandInventoryComponent.h"
#include "LurePathPreview.h"
#include "LureMotion.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "TraversalComponent.h"

#include <algorithm>
#include <cmath>

LureTuning BabyDollApplication::ResolveLure(const ContentItem& item) const
{
	LureDefaults defaults;
	if (levelScenario)
	{
		defaults.duration = levelScenario->Tune("lureDuration", 10);
		defaults.speed = levelScenario->Tune("lureSpeed", 50);
		defaults.radius = levelScenario->Tune("lureRadius", 4500);
		defaults.distance = levelScenario->Tune("lureDistance", defaults.speed * defaults.duration);
	}
	else
	{
		defaults.duration = config.lureDuration;
		defaults.speed = config.lureDistance / (std::max)(config.lureDuration, 0.001f);
		defaults.radius = item.mechanismRadius;
		defaults.distance = config.lureDistance;
	}
	if (levelScenario && item.role == "radio")
	{
		// The radio stays where it is put. Its own sound start / end / noise
		// radius apply like a duck's; an unset end is crackle + broadcast.
		defaults.duration = levelScenario->Tune("radioCrackleSeconds", 3.2f) + levelScenario->Tune("radioDuration", 10);
		LureTuning radio = LureMotion::Resolve(item, defaults);
		radio.speed = radio.distance = 0.0f;
		return radio;
	}
	return LureMotion::Resolve(item, defaults);
}

Vector3 BabyDollApplication::LureDropSpot() const
{
	if (contentScene)
		for (const auto& b : contentScene->gameplay)
			if (b.acquired && inventory->Holds(b.item.keyID))
			{
				const auto preferred = player->GetPosition() + PrototypeMath::Direction(orbit->GetYaw()) * config.playerRadius;
				if (auto spot = FindItemPlacement(b, preferred)) return *spot - Vector3{0, 20, 0};
				return player->GetPosition();
			}
	// On the floor in front of the player, where they face. A wall or a step
	// right ahead brings it closer; with no room it goes at the feet.
	const Vector3 feet = player->GetPosition();
	const Vector3 ahead = PrototypeMath::Direction(orbit->GetYaw());
	for (const float reach : {config.playerRadius, 0.f})
	{
		Vector3 p = feet + ahead * reach;
		const auto ground = space.GroundHeight(p, feet.y);
		p.y = ground.value_or(feet.y);
		if (std::abs(p.y - feet.y) < 40 && space.IsFree(p + Vector3{0, 20, 0}, 15, 30) &&
			space.CameraDistance(feet + Vector3{0, 40, 0}, ahead, reach, 0) >= reach - 1)
			return p;
	}
	return feet;
}

void BabyDollApplication::PresentLurePath()
{
	if (!lurePathPreview) { return; }
	const ContentGameplayBinding* held = nullptr;
	if (contentScene && !paused && !inspect && player->GetMode() == PlayerMode::Moving && !traversal->IsActive())
		for (const auto& binding : contentScene->gameplay)
			if (binding.item.behavior == ContentBehavior::Lure && binding.item.role != "radio" && binding.acquired &&
				!binding.destroyed && inventory->Holds(binding.item.keyID))
			{
				held = &binding;
				break;
			}
	if (!held)
	{
		lurePathPreview->Hide();
		return;
	}
	const LureTuning tuning = ResolveLure(held->item);
	const Vector3 start = LureDropSpot();
	const Vector3 direction = PrototypeMath::Direction(orbit->GetYaw());
	auto& cache = lurePathPreview->prediction;
	const Vector3 moved = start - cache.start;
	if (cache.path.empty() || moved.Dot(moved) > 1.0f || direction.Dot(cache.direction) < 0.99999f ||
		cache.distance != tuning.distance || cache.stopAngle != tuning.wallStopAngle)
	{
		cache.start = start;
		cache.direction = direction;
		cache.distance = tuning.distance;
		cache.stopAngle = tuning.wallStopAngle;
		// The path is drawn even for a lure that does not walk (speed 0): it shows where it faces.
		LureTuning walk = tuning;
		walk.speed = 1.0f;
		cache.path = LureMotion::PredictPath(space, start, direction, walk);
	}
	lurePathPreview->Show(cache.path, direction, gameTime);
}
