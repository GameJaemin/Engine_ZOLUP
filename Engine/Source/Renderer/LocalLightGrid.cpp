#include "LocalLightGrid.h"

#include <algorithm>
#include <cmath>

namespace
{
	bool IsFinite(const Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}
}

void LocalLightGrid::Build(std::span<const LightSphere> spheres)
{
	cellMasks.clear();
	countX = 0;
	countY = 0;
	countZ = 0;
	cellSize = BaseCellSize;
	everywhereLights = 0;
	// 64개면 1을 64칸 미는 것이 정의되지 않아 따로 둔다.
	const std::size_t lightCount = (std::min)(spheres.size(), MaxLights);
	allLights = lightCount == MaxLights ? ~std::uint64_t{ 0 } : (std::uint64_t{ 1 } << lightCount) - 1;

	// 칸에 넣을 조명들을 감싼 상자를 구한다. 유한하지 않은 조명은 칸 대신 모든 물체의 후보로 둔다.
	bool hasBounds = false;
	for (std::size_t index = 0; index < lightCount; ++index)
	{
		const float radius = (std::max)(spheres[index].radius, 0.0f);
		const Vector3 extent{ radius, radius, radius };
		const Vector3 low = spheres[index].center - extent;
		const Vector3 high = spheres[index].center + extent;
		if (!IsFinite(low) || !IsFinite(high))
		{
			everywhereLights |= std::uint64_t{ 1 } << index;
			continue;
		}

		origin = hasBounds ? Vector3{ (std::min)(origin.x, low.x), (std::min)(origin.y, low.y), (std::min)(origin.z, low.z) } : low;
		limit = hasBounds ? Vector3{ (std::max)(limit.x, high.x), (std::max)(limit.y, high.y), (std::max)(limit.z, high.z) } : high;
		hasBounds = true;
	}
	if (!hasBounds) { return; }

	// 상자가 너무 커서 크기가 유한하지 않으면 칸을 만들 수 없어 모든 조명을 후보로 둔다.
	const Vector3 size = limit - origin;
	if (!IsFinite(size))
	{
		everywhereLights = allLights;
		return;
	}

	// 칸 수가 MaxCells 이하가 될 때까지 칸을 키운다. 크기가 유한하므로 반복은 끝난다.
	double cellsX = 1.0;
	double cellsY = 1.0;
	double cellsZ = 1.0;
	for (;;)
	{
		cellsX = (std::max)(1.0, std::ceil(static_cast<double>(size.x) / cellSize));
		cellsY = (std::max)(1.0, std::ceil(static_cast<double>(size.y) / cellSize));
		cellsZ = (std::max)(1.0, std::ceil(static_cast<double>(size.z) / cellSize));
		if (cellsX * cellsY * cellsZ <= static_cast<double>(MaxCells)) { break; }
		cellSize *= 2.0f;
	}
	countX = static_cast<int>(cellsX);
	countY = static_cast<int>(cellsY);
	countZ = static_cast<int>(cellsZ);
	cellMasks.assign(static_cast<std::size_t>(countX) * countY * countZ, 0);

	// 조명 구를 감싼 상자가 걸친 칸마다 그 조명의 비트를 켠다.
	for (std::size_t index = 0; index < lightCount; ++index)
	{
		const std::uint64_t bit = std::uint64_t{ 1 } << index;
		if ((everywhereLights & bit) != 0) { continue; }

		const float radius = (std::max)(spheres[index].radius, 0.0f);
		const Vector3& center = spheres[index].center;
		const int x0 = ToCell(center.x - radius, origin.x, countX);
		const int x1 = ToCell(center.x + radius, origin.x, countX);
		const int y0 = ToCell(center.y - radius, origin.y, countY);
		const int y1 = ToCell(center.y + radius, origin.y, countY);
		const int z0 = ToCell(center.z - radius, origin.z, countZ);
		const int z1 = ToCell(center.z + radius, origin.z, countZ);
		for (int z = z0; z <= z1; ++z)
		{
			for (int y = y0; y <= y1; ++y)
			{
				for (int x = x0; x <= x1; ++x)
				{
					cellMasks[x + static_cast<std::size_t>(y) * countX + static_cast<std::size_t>(z) * countX * countY] |= bit;
				}
			}
		}
	}
}

std::uint64_t LocalLightGrid::FindCandidates(const AABB& bounds) const
{
	if (cellMasks.empty()) { return everywhereLights; }
	if (!IsFinite(bounds.minimum) || !IsFinite(bounds.maximum)) { return allLights; }

	// 모든 조명 구를 감싼 상자와 겹치지 않으면 칸에 넣은 조명은 하나도 닿지 않는다.
	if (bounds.maximum.x < origin.x || bounds.minimum.x > limit.x
		|| bounds.maximum.y < origin.y || bounds.minimum.y > limit.y
		|| bounds.maximum.z < origin.z || bounds.minimum.z > limit.z)
	{
		return everywhereLights;
	}

	// 조명을 넣을 때와 같은 함수로 칸을 고르므로, 두 상자가 겹치면 고른 칸도 겹친다.
	const int x0 = ToCell(bounds.minimum.x, origin.x, countX);
	const int x1 = ToCell(bounds.maximum.x, origin.x, countX);
	const int y0 = ToCell(bounds.minimum.y, origin.y, countY);
	const int y1 = ToCell(bounds.maximum.y, origin.y, countY);
	const int z0 = ToCell(bounds.minimum.z, origin.z, countZ);
	const int z1 = ToCell(bounds.maximum.z, origin.z, countZ);
	const std::size_t queryCells = static_cast<std::size_t>(x1 - x0 + 1) * (y1 - y0 + 1) * (z1 - z0 + 1);
	if (queryCells > MaxQueryCells) { return allLights; }

	std::uint64_t candidates = everywhereLights;
	for (int z = z0; z <= z1; ++z)
	{
		for (int y = y0; y <= y1; ++y)
		{
			const std::size_t row = static_cast<std::size_t>(y) * countX + static_cast<std::size_t>(z) * countX * countY;
			for (int x = x0; x <= x1; ++x)
			{
				candidates |= cellMasks[row + x];
			}
		}
	}
	return candidates;
}

int LocalLightGrid::ToCell(float coordinate, float gridOrigin, int count) const
{
	// 정수로 바꾸기 전에 실수 범위에서 자른다. 범위 밖의 큰 실수를 int로 바꾸면 결과가 정의되지 않는다.
	const float cell = std::floor((coordinate - gridOrigin) / cellSize);
	return static_cast<int>(std::clamp(cell, 0.0f, static_cast<float>(count - 1)));
}
