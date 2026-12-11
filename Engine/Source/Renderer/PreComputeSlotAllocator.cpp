#include "Renderer/PreComputeSlotAllocator.h"

#include "DataHub.h"

namespace
{
	/** layer의 칸을 firstSlot부터 끝까지 끈다. 렌더러도 파티클 칸을 끌 때 csId만 0으로 둔다. */
	void DisableSlots(std::uint8_t layer, std::uint8_t firstSlot)
	{
		auto& computeActions = Hakko::DataHub::LayerList[layer].actionPreComputes;
		for (std::uint8_t slot = firstSlot; slot < RENDER_BUILTIN_PRECOMPUTE_MAX; ++slot) { computeActions[slot].csId = 0; }
	}
}

PreComputeSlotAllocator::PreComputeSlotAllocator(std::uint8_t layer)
	: layer(layer)
{
}

std::optional<std::uint8_t> PreComputeSlotAllocator::Allocate()
{
	if (nextSlot >= RENDER_BUILTIN_PRECOMPUTE_MAX) { return std::nullopt; }
	return nextSlot++;
}

void PreComputeSlotAllocator::DisableUnused() const
{
	DisableSlots(layer, nextSlot);
}

void PreComputeSlotAllocator::DisableAll(std::uint8_t layer)
{
	DisableSlots(layer, 0);
}
