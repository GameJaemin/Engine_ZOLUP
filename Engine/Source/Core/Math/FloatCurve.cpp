#include "FloatCurve.h"

#include <algorithm>
#include <cstddef>

bool FloatCurve::IsValid() const
{
	if (keys.empty()) { return false; }

	for (std::size_t index = 1; index < keys.size(); ++index)
	{
		// 같은 x가 둘이면 그 사이 비율을 계산할 수 없으므로 엄격히 커야 한다.
		if (!(keys[index].x > keys[index - 1].x)) { return false; }
	}
	return true;
}

float FloatCurve::GetLastKeyInput() const
{
	return keys.back().x;
}

float FloatCurve::Sample(float input) const
{
	// NaN은 모든 비교가 거짓이라 이 조건에 걸려 첫 키 값을 쓴다.
	if (!(input > keys.front().x)) { return keys.front().y; }
	if (input >= keys.back().x) { return keys.back().y; }

	// input보다 x가 큰 첫 키가 뒤 키다. 위 검사 덕분에 뒤 키는 두 번째 키부터 마지막 키 사이에 있다.
	const auto next = std::upper_bound(keys.begin(), keys.end(), input,
		[](float value, const Vector2& key) { return value < key.x; });
	const Vector2& after = *next;
	const Vector2& before = *(next - 1);

	// Step은 다음 키에 닿기 전까지 앞 키 값을 유지한다.
	if (interpolation == KeyInterpolation::Step) { return before.y; }

	// Linear는 구간 안 비율로 섞는다. x가 엄격히 커지므로 분모는 0이 아니다.
	const float alpha = (input - before.x) / (after.x - before.x);
	return before.y + (after.y - before.y) * alpha;
}
