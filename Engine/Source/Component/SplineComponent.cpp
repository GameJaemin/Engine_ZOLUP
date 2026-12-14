#include "SplineComponent.h"

#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Quaternion.h"
#include "GameObject.h"

#include <algorithm>

namespace
{
	// 한 구간을 몇 개의 직선으로 나눠 길이를 잴지다. 클수록 정확하지만 느리다.
	constexpr int samplesPerSegment = 16;

	// 점 객체 하나의 위치와 방향이다. 점이 하나뿐이거나 경로 객체를 쓸 때 쓴다.
	SplineSample MakeSample(const TransformComponent& transform)
	{
		return SplineSample{ transform.GetWorldPosition(), transform.GetForwardVector(), transform.GetUpVector() };
	}

	// 꺾은선 index번째 점에서의 진행 방향이다. 앞뒤 점의 차이라 길이는 1이 아니다.
	Vector3 GetCurveDirection(const std::vector<Vector3>& curve, std::size_t index)
	{
		const std::size_t previous = index > 0 ? index - 1 : 0;
		const std::size_t next = std::min(index + 1, curve.size() - 1);
		return curve[next] - curve[previous];
	}
}

void SplineComponent::SetPoints(std::vector<TransformComponent*> newPoints)
{
	points.assign(newPoints.begin(), newPoints.end());
}

std::vector<TransformComponent*> SplineComponent::GetPoints() const
{
	std::vector<TransformComponent*> result;
	result.reserve(points.size());
	for (const WeakObjectPtr<TransformComponent>& point : points) { result.push_back(point.Get()); }
	return result;
}

float SplineComponent::GetLength() const
{
	const std::vector<Vector3> curve = GetCurvePositions();
	float length = 0.0f;
	for (std::size_t index = 1; index < curve.size(); ++index) { length += (curve[index] - curve[index - 1]).Length(); }
	return length;
}

SplineSample SplineComponent::GetSampleAtDistance(float distance) const
{
	const std::vector<const TransformComponent*> validPoints = GetValidPoints();
	if (validPoints.empty())
	{
		const GameObject* owner = GetGameObject();
		const TransformComponent* transform = owner != nullptr ? owner->GetComponent<TransformComponent>() : nullptr;
		return transform != nullptr ? MakeSample(*transform) : SplineSample{};
	}
	if (validPoints.size() == 1) { return MakeSample(*validPoints.front()); }

	std::vector<Vector3> positions;
	positions.reserve(validPoints.size());
	for (const TransformComponent* point : validPoints) { positions.push_back(point->GetWorldPosition()); }
	const std::vector<Vector3> curve = BuildCurve(positions);

	// distance가 curve[index - 1]과 curve[index] 사이 alpha 비율 자리에 있다. 길이를 넘으면 끝점이다.
	std::size_t index = curve.size() - 1;
	float alpha = 1.0f;
	float remaining = std::max(distance, 0.0f);
	for (std::size_t candidate = 1; candidate < curve.size(); ++candidate)
	{
		const float step = (curve[candidate] - curve[candidate - 1]).Length();
		if (step > 0.0f && remaining <= step)
		{
			index = candidate;
			alpha = remaining / step;
			break;
		}
		remaining -= step;
	}

	SplineSample sample;
	sample.position = Vector3::Lerp(curve[index - 1], curve[index], alpha);

	// 점 객체의 회전을 구간 안 비율로 섞는다. 점 객체를 굴리면 그 자리에서 위쪽도 함께 굴러간다.
	const std::size_t segment = (index - 1) / samplesPerSegment;
	const float segmentAlpha = (static_cast<float>((index - 1) % samplesPerSegment) + alpha) / samplesPerSegment;
	const Quaternion pointRotation = Quaternion::Slerp(validPoints[segment]->GetWorldTransform().rotation, validPoints[segment + 1]->GetWorldTransform().rotation, segmentAlpha);
	const Matrix4x4 pointAxes = Matrix4x4::CreateFromQuaternion(pointRotation);
	const Vector3 pointForward{ pointAxes.m[2][0], pointAxes.m[2][1], pointAxes.m[2][2] };
	const Vector3 pointUp{ pointAxes.m[1][0], pointAxes.m[1][1], pointAxes.m[1][2] };

	// 꺾은선 꼭짓점마다의 방향을 섞어 진행 방향이 조각마다 끊겨 돌지 않게 한다.
	const Vector3 tangent = Vector3::Lerp(GetCurveDirection(curve, index - 1), GetCurveDirection(curve, index), alpha).Normalized();
	if (tangent.Dot(tangent) == 0.0f)
	{
		// 점이 모두 겹쳐 진행 방향이 없으면 점 객체의 방향을 쓴다.
		sample.tangent = pointForward;
		sample.up = pointUp;
		return sample;
	}

	// 점의 위쪽에서 진행 방향 성분을 빼 직각으로 맞춘다. 진행 방향이 점의 위쪽과 평행하면(세로 전선) 점의 전방을 대신 쓴다.
	Vector3 up = (pointUp - tangent * pointUp.Dot(tangent)).Normalized();
	if (up.Dot(up) == 0.0f) { up = (pointForward - tangent * pointForward.Dot(tangent)).Normalized(); }
	sample.tangent = tangent;
	sample.up = up;
	return sample;
}

std::vector<Vector3> SplineComponent::GetCurvePositions() const
{
	std::vector<Vector3> positions;
	for (const TransformComponent* point : GetValidPoints()) { positions.push_back(point->GetWorldPosition()); }
	return BuildCurve(positions);
}

std::vector<const TransformComponent*> SplineComponent::GetValidPoints() const
{
	std::vector<const TransformComponent*> validPoints;
	validPoints.reserve(points.size());
	for (const WeakObjectPtr<TransformComponent>& point : points)
	{
		if (const TransformComponent* transform = point.Get()) { validPoints.push_back(transform); }
	}
	return validPoints;
}

std::vector<Vector3> SplineComponent::BuildCurve(const std::vector<Vector3>& positions)
{
	if (positions.size() < 2) { return positions; }

	std::vector<Vector3> curve;
	curve.reserve((positions.size() - 1) * samplesPerSegment + 1);
	curve.push_back(positions.front());
	for (std::size_t segment = 0; segment + 1 < positions.size(); ++segment)
	{
		for (int sample = 1; sample <= samplesPerSegment; ++sample)
		{
			curve.push_back(EvaluateSegment(positions, segment, static_cast<float>(sample) / samplesPerSegment));
		}
	}
	return curve;
}

Vector3 SplineComponent::EvaluateSegment(const std::vector<Vector3>& positions, std::size_t segment, float alpha)
{
	const Vector3& p1 = positions[segment];
	const Vector3& p2 = positions[segment + 1];
	const Vector3 p0 = segment > 0 ? positions[segment - 1] : p1 * 2.0f - p2;
	const Vector3 p3 = segment + 2 < positions.size() ? positions[segment + 2] : p2 * 2.0f - p1;
	return Vector3::CatmullRom(p0, p1, p2, p3, alpha);
}
