#pragma once

#include "Component.h"
#include "Core/Math/Vector3.h"
#include "WeakObjectPtr.h"

#include <cstddef>
#include <vector>

class TransformComponent;

/** 경로 위 한 지점의 월드 위치와 방향이다. 두 방향은 길이 1이고 서로 직각이다. */
struct SplineSample
{
	Vector3 position;
	// 진행 방향이다.
	Vector3 tangent = { 0.0f, 0.0f, 1.0f };
	// 위쪽 방향이다.
	Vector3 up = { 0.0f, 1.0f, 0.0f };
};

/**
 * 점 객체 목록을 순서대로 지나는 경로다. 점은 같은 World의 다른 객체이며, 경로 객체의 자식으로 두면 복제할 때 새 점을 가리킨다.
 */
class SplineComponent : public Component
{
	// 점
public:
	/** 경로가 지날 순서대로 점 객체의 TransformComponent 목록을 받는다. 비어 있는 칸(nullptr)은 경로에서 건너뛴다. */
	void SetPoints(std::vector<TransformComponent*> newPoints);
	/** 점 목록을 복사해 준다. 비어 있거나 점 객체가 삭제된 칸은 nullptr다. */
	std::vector<TransformComponent*> GetPoints() const;

private:
	// 경로 순서. 비소유이며 점 객체가 삭제되면 그 칸의 Get이 nullptr다.
	std::vector<WeakObjectPtr<TransformComponent>> points;

	// 경로 위 위치
public:
	/** 점 객체들을 곡선으로 이은 경로 길이를 cm로 반환한다. 유효한 점이 2개 미만이면 0이다. */
	float GetLength() const;

	/**
	 * 첫 점에서 distance(cm)만큼 간 지점의 위치와 방향이다. distance는 0에서 길이 사이로 제한한다.
	 * 위쪽은 앞뒤 점 객체의 회전을 구간 비율로 섞어 구한 뒤 진행 방향과 직각으로 맞춘다.
	 * 유효한 점이 하나면 그 점, 없으면 경로 객체의 위치와 방향이다.
	 */
	SplineSample GetSampleAtDistance(float distance) const;

	/**
	 * 경로를 짧은 직선으로 나눈 꺾은선의 월드 위치들이다. 첫 점에서 시작해 점 사이마다 같은 개수로 나눈다.
	 * 유효한 점이 하나면 그 점 하나, 없으면 빈 목록이다.
	 */
	std::vector<Vector3> GetCurvePositions() const;

private:
	// 사라진 점을 뺀 점 객체들을 순서대로 반환한다.
	std::vector<const TransformComponent*> GetValidPoints() const;
	// 점 위치들을 짧은 직선으로 나눈 꺾은선이다. GetCurvePositions의 계산 본체다.
	static std::vector<Vector3> BuildCurve(const std::vector<Vector3>& positions);
	// segment번째 점에서 다음 점까지의 곡선 위 alpha 위치다. 앞뒤 점이 없으면 끝점을 바깥으로 연장한 점을 쓴다.
	static Vector3 EvaluateSegment(const std::vector<Vector3>& positions, std::size_t segment, float alpha);
};
