#pragma once

#include <cmath>
#include <cstddef>
#include <optional>
#include <random>

/** 직전 샘플을 제외한 나머지 중 균등 선택한다. 단일 샘플 큐는 그대로 재사용한다. */
inline std::optional<std::size_t> ChooseSoundVariant(std::size_t count, std::optional<std::size_t> previous, std::mt19937& random)
{
	if (count == 0) { return std::nullopt; }
	if (count == 1) { return 0; }
	const bool excludePrevious = previous && *previous < count;
	std::uniform_int_distribution<std::size_t> distribution(0, count - (excludePrevious ? 2 : 1));
	std::size_t index = distribution(random);
	if (excludePrevious && index >= *previous) { ++index; }
	return index;
}

/** 실제 이동 거리를 누적한다. fullStrideCm는 양발 한 주기이며 순간이동은 발걸음으로 세지 않는다. */
class FootstepSoundClock
{
public:
	bool Advance(float distanceCm, float fullStrideCm)
	{
		if (!std::isfinite(distanceCm) || !std::isfinite(fullStrideCm) || distanceCm < 0.0f || distanceCm >= 100.0f || fullStrideCm <= 0.0f)
		{
			Reset();
			return false;
		}
		phase += distanceCm / fullStrideCm * 2.0f;
		if (phase < 1.0f) { return false; }
		phase = std::fmod(phase, 1.0f);
		return true;
	}

	void Reset()
	{
		phase = 0.0f;
	}

private:
	float phase = 0.0f;
};
