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
	if (i.behavior == ContentBehavior::Passage)
	{
		// Both mouths share the same authored size; the middle of a long passage is never an entry.
		Vector3 h{padding.x, padding.y, padding.z};
		return {{i.entryPoint, h}, {i.exitPoint, h}};
	}
	if (i.behavior == ContentBehavior::Hiding)
	{
		// Use the authored entry side, rather than requiring the camera to hit the tabletop.
		return {{i.entryPoint, {half.x + padding.x, padding.y, half.z + padding.z}}};
	}
	if (i.behavior == ContentBehavior::Door || i.behavior == ContentBehavior::Key || i.behavior == ContentBehavior::Lure)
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

