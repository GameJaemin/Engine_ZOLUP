#pragma once
#include "ContentScene.h"
#include <vector>

namespace InteractionVolumes
{
struct Box
{
	Vector3 center;
	Vector3 half;
};
// Default horizontal margin (cm) around a passage's automatic trigger box.
constexpr float PassageMargin = 30.0f;
bool IsTarget(const ContentItem& item);
bool IsExplicit(const ContentItem& item);
// The LV1/LV2 key cards (role card1/card2): picked up from around the card,
// not from an authored front point.
bool IsPickupCard(const ContentItem& item);
// Automatic passage trigger: wraps entry, exit and body plus PassageMargin.
Box PassageDefault(const ContentItem& item);
// Boxes are in placement-local coordinates. Empty extents request a role default.
std::vector<Box> Boxes(const ContentItem& item, float reach = 150.0f);
bool Contains(const ContentItem& item, const Vector3& player, float reach = 150.0f);
bool Valid(const Vector3& half);
}

