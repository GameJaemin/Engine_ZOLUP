#include "InteractionTrigger.h"
#include "InteractionVolumes.h"
#include "PrototypeMapComponent.h"
#include "Component/BoxColliderComponent.h"
#include "GameObject.h"
#include "Physics/CollisionProfile.h"

namespace InteractionTrigger
{
namespace
{
bool BlocksAnything(const BoxColliderComponent& collider)
{
	for (std::size_t c = 0; c < MaxCollisionChannelCount; ++c)
	{
		const auto channel = static_cast<CollisionChannel>(c);
		if (CollisionProfile::Get().IsChannelDefined(channel) && collider.GetResponseToChannel(channel) == CollisionResponse::Block)
			return true;
	}
	return false;
}
}

BoxColliderComponent* Find(GameObject& placement) { return placement.GetComponent<BoxColliderComponent>(); }
const BoxColliderComponent* Find(const GameObject& placement) { return placement.GetComponent<BoxColliderComponent>(); }

bool IsSensor(const BoxColliderComponent& collider)
{
	return collider.GetResponseToChannel(CollisionChannel::Pawn) == CollisionResponse::Overlap && !BlocksAnything(collider);
}

bool IsPlayTrigger(const BoxColliderComponent& collider)
{
	const auto pawn = collider.GetResponseToChannel(CollisionChannel::Pawn);
	return (pawn == CollisionResponse::Overlap || pawn == CollisionResponse::Ignore) && !BlocksAnything(collider);
}

bool IsTriggerObject(const GameObject& object)
{
	// Only interactable placements: scenario trigger volumes (TriggerContentComponent)
	// carry their own sensors, managed elsewhere.
	const auto* box = Find(object);
	const auto* placement = object.GetComponent<PrototypePlacementComponent>();
	if (!box || !placement) return false;
	auto item = placement->item;
	item.enabled = true;
	return InteractionVolumes::IsTarget(item) && IsPlayTrigger(*box);
}

void Configure(BoxColliderComponent& collider)
{
	(void)collider.SetCollisionChannel(CollisionChannel::WorldDynamic);
	for (std::size_t c = 0; c < MaxCollisionChannelCount; ++c)
	{
		const auto channel = static_cast<CollisionChannel>(c);
		if (CollisionProfile::Get().IsChannelDefined(channel))
			(void)collider.SetResponseToChannel(channel, channel == CollisionChannel::Pawn ? CollisionResponse::Overlap : CollisionResponse::Ignore);
	}
}

void SetOn(BoxColliderComponent& collider, bool on)
{
	(void)collider.SetResponseToChannel(CollisionChannel::Pawn, on ? CollisionResponse::Overlap : CollisionResponse::Ignore);
	if (!on) collider.UnregisterStaticBody();
}
}
