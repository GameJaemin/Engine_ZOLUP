#include "UI/UIScale.h"

#include <algorithm>
#include <cassert>

namespace
{
	// 창이 최소화되어 크기가 0이어도 역변환이 가능하도록 둔 하한이다. Unreal과 같은 값이다.
	constexpr float MinimumUIScale = 0.01f;
}

float ComputeUIScale(const Vector2& viewportSize, const Vector2& designSize)
{
	assert(designSize.x > 0.0f && designSize.y > 0.0f && "기준 해상도는 0보다 커야 한다.");

	const float scale = std::min(viewportSize.x / designSize.x, viewportSize.y / designSize.y);
	return std::max(scale, MinimumUIScale);
}

Geometry MakeRootGeometry(const Vector2& viewportPosition, const Vector2& viewportSize, float uiScale)
{
	assert(uiScale > 0.0f && "UI 배율은 0보다 커야 한다.");

	const Vector2 rootSize{ viewportSize.x / uiScale, viewportSize.y / uiScale };
	return Geometry::MakeRoot(rootSize, LayoutTransform{ uiScale, viewportPosition });
}
