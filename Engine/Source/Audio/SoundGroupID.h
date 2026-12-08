#pragma once

#include <cstdint>

/** AudioSystem이 발급하는 소리 묶음 ID다. 0은 묶음 없음이다. 발급한 시스템에서만 사용한다. */
struct SoundGroupID
{
	std::uint64_t value = 0;

	bool operator==(const SoundGroupID&) const = default;
};
