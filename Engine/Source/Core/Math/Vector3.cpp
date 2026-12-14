#include "Vector3.h"

Vector3 Vector3::CatmullRom(const Vector3& p0, const Vector3& p1, const Vector3& p2, const Vector3& p3, float alpha)
{
	const float length01 = (p1 - p0).Length();
	const float length12 = (p2 - p1).Length();
	const float length23 = (p3 - p2).Length();
	// 겹친 점이 있으면 아래 식이 0으로 나누므로 직선으로 잇는다. 단위는 cm다.
	constexpr float minLength = 0.01f;
	if (length01 < minLength || length12 < minLength || length23 < minLength) { return Lerp(p1, p2, alpha); }

	// 구간 간격은 거리의 제곱근(구심 방식)이다. 점 간격이 고르지 않아도 곡선이 고리를 만들거나 크게 튀지 않는다.
	const float t0 = 0.0f;
	const float t1 = t0 + std::sqrt(length01);
	const float t2 = t1 + std::sqrt(length12);
	const float t3 = t2 + std::sqrt(length23);
	const float t = t1 + (t2 - t1) * alpha;

	const Vector3 a1 = p0 * ((t1 - t) / (t1 - t0)) + p1 * ((t - t0) / (t1 - t0));
	const Vector3 a2 = p1 * ((t2 - t) / (t2 - t1)) + p2 * ((t - t1) / (t2 - t1));
	const Vector3 a3 = p2 * ((t3 - t) / (t3 - t2)) + p3 * ((t - t2) / (t3 - t2));
	const Vector3 b1 = a1 * ((t2 - t) / (t2 - t0)) + a2 * ((t - t0) / (t2 - t0));
	const Vector3 b2 = a2 * ((t3 - t) / (t3 - t1)) + a3 * ((t - t1) / (t3 - t1));
	return b1 * ((t2 - t) / (t2 - t1)) + b2 * ((t - t1) / (t2 - t1));
}
