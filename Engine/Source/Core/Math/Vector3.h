#pragma once

#include <cmath>

struct Vector3
{
	/** 각 성분의 합을 반환하며 두 피연산자는 바꾸지 않는다. */
	Vector3 operator+(const Vector3& other) const
	{
		return Vector3{ x + other.x, y + other.y, z + other.z };
	}

	/** 각 성분의 차이를 반환하며 두 피연산자는 바꾸지 않는다. */
	Vector3 operator-(const Vector3& other) const
	{
		return Vector3{ x - other.x, y - other.y, z - other.z };
	}

	/** 각 성분에 scalar를 곱한 새 벡터를 반환한다. */
	Vector3 operator*(float scalar) const
	{
		return Vector3{ x * scalar, y * scalar, z * scalar };
	}

	/** 각 성분을 scalar로 나눈 새 벡터를 반환한다. scalar는 0이 아니어야 한다. */
	Vector3 operator/(float scalar) const
	{
		return Vector3{ x / scalar, y / scalar, z / scalar };
	}

	/** other의 각 성분을 현재 벡터에 더하고 자기 자신의 참조를 반환한다. */
	Vector3& operator+=(const Vector3& other)
	{
		x += other.x;
		y += other.y;
		z += other.z;
		return *this;
	}

	/** other의 각 성분을 현재 벡터에서 빼고 자기 자신의 참조를 반환한다. */
	Vector3& operator-=(const Vector3& other)
	{
		x -= other.x;
		y -= other.y;
		z -= other.z;
		return *this;
	}

	/** 두 벡터의 내적을 반환한다. */
	float Dot(const Vector3& other) const
	{
		return x * other.x + y * other.y + z * other.z;
	}

	/** 두 벡터의 외적을 반환한다. 입력 순서를 바꾸면 결과의 부호가 반대가 된다. */
	Vector3 Cross(const Vector3& other) const
	{
		return Vector3{ y * other.z - z * other.y, z * other.x - x * other.z, x * other.y - y * other.x };
	}

	float Length() const
	{
		return std::sqrt(Dot(*this));
	}

	/** 원본을 유지하고 단위 벡터를 반환한다. 길이가 0.00001f 이하면 영벡터를 반환한다. */
	Vector3 Normalized() const
	{
		const float length = Length();
		return length > 0.00001f ? *this / length : Vector3{};
	}

	/** from에서 to까지 alpha 비율만큼 간 값을 반환한다. alpha가 0이면 from, 1이면 to이며 범위를 제한하지 않는다. */
	static Vector3 Lerp(const Vector3& from, const Vector3& to, float alpha)
	{
		return from * (1.0f - alpha) + to * alpha;
	}

	/**
	 * p1에서 p2까지의 구심 Catmull-Rom 곡선 위 점을 반환한다. alpha가 0이면 p1, 1이면 p2다.
	 * p0과 p3는 앞뒤 점이며 휘는 방향만 정한다. 이웃한 두 점이 겹치면 p1과 p2를 직선으로 잇는다.
	 */
	static Vector3 CatmullRom(const Vector3& p0, const Vector3& p1, const Vector3& p2, const Vector3& p3, float alpha);

	/** 모든 성분이 정확히 같으면 true다. NaN이 있으면 항상 false다. */
	bool operator==(const Vector3& other) const = default;

	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};
