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
bool IsTarget(const ContentItem& item);
bool IsExplicit(const ContentItem& item);
// Boxes are in placement-local coordinates. Empty extents request a role default.
std::vector<Box> Boxes(const ContentItem& item, float reach = 150.0f);
bool Contains(const ContentItem& item, const Vector3& player, float reach = 150.0f);
bool Valid(const Vector3& half);
}

