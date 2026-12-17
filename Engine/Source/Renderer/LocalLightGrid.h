#pragma once

#include "Core/Math/AABB.h"
#include "Core/Math/Vector3.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

/** 격자에 넣을 조명의 영향 범위다. 단위는 cm다. */
struct LightSphere
{
	Vector3 center;
	// 호출자가 실제 거리 검사에 쓰는 범위와 같아야 한다. 그래야 닿는 조명이 후보에서 빠지지 않는다.
	float radius = 0.0f;
};

/**
 * 로컬 조명 구를 고정 크기 칸에 나눠 담아, 경계 상자에 닿을 수 있는 조명을 빠르게 찾는다.
 * 칸마다 조명 번호의 비트 묶음을 두며 조명 번호 i는 비트 i다. 찾은 값은 후보라서 실제로 닿는지는 호출자가 다시 검사한다.
 */
class LocalLightGrid
{
public:
	static constexpr std::size_t MaxLights = 64;

	/** 조명 구로 칸을 다시 만든다. 조명은 MaxLights개 이하여야 하며, 비어 있으면 모든 조회가 0을 돌려준다. */
	void Build(std::span<const LightSphere> spheres);

	/** bounds가 덮는 칸들의 비트 묶음을 OR해 돌려준다. 칸 밖이면 닿는 조명이 없어 0이고, 덮는 칸이 너무 많으면 모든 조명이다. */
	std::uint64_t FindCandidates(const AABB& bounds) const;

private:
	// 칸 한 변(cm)이다. Level_Main 조명 범위 중앙값(약 465 cm)에 맞췄고, 칸 수가 MaxCells를 넘으면 두 배씩 키운다.
	static constexpr float BaseCellSize = 500.0f;
	// 칸마다 8바이트라 최대 32 KB다.
	static constexpr std::size_t MaxCells = 4096;
	// 바닥처럼 큰 물체는 칸을 하나씩 OR하기보다 모든 조명을 후보로 넘기는 편이 싸다.
	static constexpr std::size_t MaxQueryCells = 512;

	/** 좌표 하나가 들어가는 칸 번호다. 격자 밖이면 끝 칸으로 붙인다. */
	int ToCell(float coordinate, float gridOrigin, int count) const;

	// 격자의 최소 모서리다. 모든 조명 구를 감싼 상자의 최소 모서리와 같다.
	Vector3 origin;
	// 격자의 최대 모서리다. 이 상자 밖의 물체에는 닿는 조명이 없다.
	Vector3 limit;
	float cellSize = BaseCellSize;
	int countX = 0;
	int countY = 0;
	int countZ = 0;
	// 조명 수만큼 켠 비트다.
	std::uint64_t allLights = 0;
	// 위치나 범위가 유한하지 않아 칸에 넣지 못한 조명이다. 어느 물체에나 후보로 넘긴다.
	std::uint64_t everywhereLights = 0;
	// 칸 번호 x + y * countX + z * countX * countY의 비트 묶음이다.
	std::vector<std::uint64_t> cellMasks;
};
