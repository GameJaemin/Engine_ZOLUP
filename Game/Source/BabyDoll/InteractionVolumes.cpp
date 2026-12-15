#include "InteractionVolumes.h"
#include <algorithm>
#include <cmath>

namespace InteractionVolumes
{
bool Valid(const Vector3& half)
{
	return std::isfinite(half.x) && std::isfinite(half.y) && std::isfinite(half.z) &&
		half.x > 0 && half.y > 0 && half.z > 0;
}
bool IsExplicit(const ContentItem& item) { return Valid(item.interactionBoxHalf); }
bool IsPickupCard(const ContentItem& item) { return item.role == "card1" || item.role == "card2"; }
Box PassageDefault(const ContentItem& i)
{
	// One box around the whole passage: both mouths, the passage body and a
	// world-space margin on every horizontal side, so a player standing beside
	// it or pressed against it is inside. Placement-local, like every box.
	const auto scale = i.transform.scale;
	const auto local = [](float world, float s) { return world / (std::max)(std::abs(s), .001f); };
	const Vector3 a = i.entryPoint, b = i.exitPoint;
	Vector3 low{(std::min)(a.x, b.x), (std::min)(a.y, b.y), (std::min)(a.z, b.z)};
	Vector3 high{(std::max)(a.x, b.x), (std::max)(a.y, b.y), (std::max)(a.z, b.z)};
	const Vector3 bodyLow = i.collisionOffset - i.halfExtents, bodyHigh = i.collisionOffset + i.halfExtents;
	low.x = (std::min)(low.x, bodyLow.x); low.z = (std::min)(low.z, bodyLow.z);
	high.x = (std::max)(high.x, bodyHigh.x); high.z = (std::max)(high.z, bodyHigh.z);
	low.x -= local(PassageMargin, scale.x); high.x += local(PassageMargin, scale.x);
	low.z -= local(PassageMargin, scale.z); high.z += local(PassageMargin, scale.z);
	// Mouths stand on the floor: accept feet slightly below and well above it.
	low.y -= local(50.0f, scale.y); high.y += local(150.0f, scale.y);
	return {(low + high) * .5f, (high - low) * .5f};
}
bool IsTarget(const ContentItem& i)
{
	return i.enabled && (i.behavior == ContentBehavior::Hiding || i.behavior == ContentBehavior::Passage ||
		i.behavior == ContentBehavior::Door || i.behavior == ContentBehavior::Key ||
		i.behavior == ContentBehavior::Lure || i.behavior == ContentBehavior::Mechanism ||
		i.behavior == ContentBehavior::EvacuationMap);
}
std::vector<Box> Boxes(const ContentItem& i, float reach)
{
	if (IsExplicit(i)) return {{i.interactionBoxCenter, i.interactionBoxHalf}};
	const auto scale = i.transform.scale;
	const Vector3 padding{reach / (std::max)(std::abs(scale.x), .001f),
		reach / (std::max)(std::abs(scale.y), .001f), reach / (std::max)(std::abs(scale.z), .001f)};
	const Vector3 half = i.halfExtents;
	if (i.behavior == ContentBehavior::Passage) return {PassageDefault(i)};
	if (i.behavior == ContentBehavior::Hiding)
	{
		// Use the authored entry side, rather than requiring the camera to hit the tabletop.
		return {{i.entryPoint, {half.x + padding.x, padding.y, half.z + padding.z}}};
	}
	// A key card lying on furniture is picked up from any side, like a key:
	// its reach surrounds the card, whatever way it is turned or scaled.
	if (i.behavior == ContentBehavior::Door || i.behavior == ContentBehavior::Key || i.behavior == ContentBehavior::Lure ||
		IsPickupCard(i))
		return {{i.collisionOffset, half + padding}};
	// Devices/readable signs have an authored front interaction point.
	return {{i.entryPoint, {half.x + padding.x, half.y + padding.y, padding.z}}};
}
bool Contains(const ContentItem& i, const Vector3& player, float reach)
{
	Matrix4x4 inverse;
	if (!i.transform.ToMatrix().GetAffineInverse(inverse)) return false;
	const auto p = inverse.TransformPoint(player);
	for (const auto& b : Boxes(i, reach))
	{
		const auto d = p - b.center;
		if (std::abs(d.x) <= b.half.x && std::abs(d.y) <= b.half.y && std::abs(d.z) <= b.half.z) return true;
	}
	return false;
}
}

