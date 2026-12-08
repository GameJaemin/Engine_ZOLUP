#include "UI/Geometry.h"

#include <cassert>

Vector2 LayoutTransform::TransformPoint(const Vector2& point) const
{
	return Vector2{ scale * point.x + translation.x, scale * point.y + translation.y };
}

LayoutTransform LayoutTransform::Inverse() const
{
	assert(scale > 0.0f && "LayoutTransform의 scale은 0보다 커야 한다.");

	const float inverseScale = 1.0f / scale;
	return LayoutTransform{ inverseScale, Vector2{ -translation.x * inverseScale, -translation.y * inverseScale } };
}

LayoutTransform LayoutTransform::Concatenate(const LayoutTransform& outer) const
{
	return LayoutTransform{ outer.scale * scale, outer.TransformPoint(translation) };
}

Geometry::Geometry(const Vector2& newLocalSize, const LayoutTransform& newLocalToAbsolute)
	: localSize(newLocalSize)
	, localToAbsolute(newLocalToAbsolute)
{
}

Geometry Geometry::MakeRoot(const Vector2& rootSize, const LayoutTransform& rootToAbsolute)
{
	// 부모가 없으므로 항등 변환(화면 자체)을 부모로 보고 자식을 만드는 것과 같다.
	return Geometry{}.MakeChild(rootSize, rootToAbsolute);
}

Geometry Geometry::MakeChild(const Vector2& childSize, const LayoutTransform& childToLocal) const
{
	return Geometry{ childSize, childToLocal.Concatenate(localToAbsolute) };
}

Vector2 Geometry::LocalToAbsolute(const Vector2& localPoint) const
{
	return localToAbsolute.TransformPoint(localPoint);
}

Vector2 Geometry::AbsoluteToLocal(const Vector2& absolutePoint) const
{
	return localToAbsolute.Inverse().TransformPoint(absolutePoint);
}

Vector2 Geometry::GetAbsolutePosition() const
{
	return localToAbsolute.translation;
}

Vector2 Geometry::GetAbsoluteSize() const
{
	return Vector2{ localSize.x * localToAbsolute.scale, localSize.y * localToAbsolute.scale };
}

float Geometry::GetAbsoluteScale() const
{
	return localToAbsolute.scale;
}

bool Geometry::IsUnderLocation(const Vector2& absolutePoint) const
{
	const Vector2 localPoint = AbsoluteToLocal(absolutePoint);
	return localPoint.x >= 0.0f && localPoint.x < localSize.x
		&& localPoint.y >= 0.0f && localPoint.y < localSize.y;
}
