#include "HideTableComponent.h"

void HideTableComponent::Enter(bool chasing, const Vector3& entry)
{
	entryPosition = entry;
	breakableOccupancy = breakable && remainingUses == 0;
	if (breakable && chasing && remainingUses > 0) { --remainingUses; }
}

void HideTableComponent::Leave() { breakableOccupancy = false; }
void HideTableComponent::Break() { broken = true; breakableOccupancy = false; }

void HideTableComponent::Restore(const HideTableSnapshot& snapshot)
{
	remainingUses = snapshot.remainingUses;
	broken = snapshot.broken;
	breakableOccupancy = false;
}

std::vector<Vector3> HideTableComponent::AvailableExits(const GameplaySpace& space) const
{
	std::vector<Vector3> exits;
	GameplaySpace candidateSpace = space;
	if (authored && obstacleIndex < candidateSpace.obstacles.size()) { candidateSpace.obstacles[obstacleIndex].enabled = false; }
	const Vector3 anchor = authored ? authoredExit : center + Vector3{0, 0, 230};
	const Vector3 axis = anchor - center;
	for (Vector3 offset : {axis, Vector3{axis.z, 0, -axis.x}, axis * -1.0f, Vector3{-axis.z, 0, axis.x}})
	{
		const Vector3 candidate = center + offset;
		const auto ground = candidateSpace.GroundHeight(candidate, candidate.y);
		if (ground && std::abs(*ground - candidate.y) < 1.0f && candidateSpace.IsFree(candidate, 30, 120)
			&& candidateSpace.CanTraverse(center, candidate, 30, 45))
		{
			exits.push_back(candidate);
		}
	}
	return exits;
}

bool HideTableComponent::FindExit(float viewYaw, const Vector3&, const GameplaySpace& space, Vector3& exit, bool forced) const
{
	const auto exits = AvailableExits(space);
	const Vector3 facing = PrototypeMath::Direction(viewYaw);
	const auto score = [&](const Vector3& candidate)
	{
		return (candidate - center).Dot(facing) / (std::max)(1.0f, PrototypeMath::Distance(candidate, center));
	};
	if (!exits.empty())
	{
		exit = *std::max_element(exits.begin(), exits.end(), [&](const auto& a, const auto& b) { return score(a) < score(b); });
		return true;
	}
	if (forced && broken && space.IsFree(center, 30.0f, 120.0f)) { exit = center; return true; }
	return false;
}
