#pragma once

#include <cstdint>
#include <optional>

/**
 * 한 레이어의 PreCompute 칸(레이어당 RENDER_BUILTIN_PRECOMPUTE_MAX개)을 한 프레임 동안 앞에서부터 나눠 준다.
 * 파티클과 털이 같은 칸을 쓰므로 칸 번호는 이 객체에서만 받는다. 먼저 받는 쪽이 우선이며, 파티클이 털보다 먼저 받는다.
 * 칸 설정은 다시 쓰기 전까지 레이어에 남으므로 다 나눠 준 뒤 DisableUnused를 부른다.
 */
class PreComputeSlotAllocator
{
public:
	/** layer는 렌더러 레이어 수보다 작아야 한다. */
	explicit PreComputeSlotAllocator(std::uint8_t layer);

	/** 다음 빈 칸 번호를 반환한다. 다 나눠 줬으면 nullopt다. */
	std::optional<std::uint8_t> Allocate();

	/** 이번 프레임에 나눠 주지 않은 칸을 모두 끈다. 꺼진 칸은 계산하지 않는다. */
	void DisableUnused() const;

	/** layer의 칸을 모두 끈다. 장면을 그리지 않는 프레임에 해제된 버퍼로 계산이 돌지 않게 할 때 쓴다. */
	static void DisableAll(std::uint8_t layer);

private:
	std::uint8_t layer = 0;
	// 다음에 나눠 줄 칸 번호다. RENDER_BUILTIN_PRECOMPUTE_MAX면 다 나눠 준 것이다.
	std::uint8_t nextSlot = 0;
};
