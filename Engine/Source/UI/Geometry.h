#pragma once

#include "Core/Math/Vector2.h"

/**
 * 위젯 레이아웃의 2D 변환이다. 점 p를 scale * p + translation으로 옮긴다. 회전은 담지 않는다.
 * scale은 가로세로 공통 배율이며 0보다 커야 한다. translation은 픽셀 단위다.
 */
struct LayoutTransform
{
	float scale = 1.0f;
	Vector2 translation;

	/** point를 scale배 한 뒤 translation만큼 옮긴 점을 반환한다. */
	Vector2 TransformPoint(const Vector2& point) const;

	/** 이 변환을 되돌리는 변환을 반환한다. scale은 0보다 커야 한다. */
	LayoutTransform Inverse() const;

	/** 이 변환을 먼저, outer를 나중에 적용하는 하나의 변환을 반환한다. */
	LayoutTransform Concatenate(const LayoutTransform& outer) const;
};

/**
 * 위젯 하나가 배치된 결과다. 위젯 기준 크기와 위젯 좌표를 절대 좌표로 옮기는 변환을 가진다.
 * 절대 좌표는 뷰포트 출력 대상의 픽셀이며 왼쪽 위가 원점, y는 아래로 증가한다.
 * MakeRoot 또는 MakeChild로만 만든다. 기본 생성 값은 크기 0, 항등 변환이다.
 */
class Geometry
{
public:
	Geometry() = default;

	/** 트리 맨 위 위젯의 Geometry를 만든다. rootToAbsolute는 루트 좌표를 절대 좌표로 옮긴다. */
	static Geometry MakeRoot(const Vector2& rootSize, const LayoutTransform& rootToAbsolute);

	/** 이 위젯 안에 놓인 자식의 Geometry를 만든다. childToLocal은 자식 좌표를 이 위젯 좌표로 옮긴다. */
	Geometry MakeChild(const Vector2& childSize, const LayoutTransform& childToLocal) const;

	/** 위젯 좌표의 점을 절대 좌표로 옮긴다. */
	Vector2 LocalToAbsolute(const Vector2& localPoint) const;

	/** 절대 좌표의 점을 위젯 좌표로 옮긴다. */
	Vector2 AbsoluteToLocal(const Vector2& absolutePoint) const;

	/** 위젯 기준 단위의 크기다. */
	const Vector2& GetLocalSize() const { return localSize; }

	/** 절대 좌표에서의 왼쪽 위다. */
	Vector2 GetAbsolutePosition() const;

	/** 절대 좌표에서의 크기다. 위젯 기준 크기에 배율을 곱한 값이다. */
	Vector2 GetAbsoluteSize() const;

	/** 위젯 기준 단위 1이 절대 좌표 몇 픽셀인지다. 루트 Geometry에서는 UIScale과 같다. */
	float GetAbsoluteScale() const;

	/** 절대 좌표의 점이 이 위젯 영역 안이면 true다. 왼쪽과 위 경계는 포함하고 오른쪽과 아래 경계는 제외한다. */
	bool IsUnderLocation(const Vector2& absolutePoint) const;

private:
	Geometry(const Vector2& newLocalSize, const LayoutTransform& newLocalToAbsolute);

private:
	Vector2 localSize;               // 위젯 기준 단위의 크기
	LayoutTransform localToAbsolute; // 위젯 좌표 -> 절대 좌표
};
