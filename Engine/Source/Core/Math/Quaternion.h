#pragma once

#include <optional>

struct EulerAngles;
struct Matrix4x4;
struct Vector3;

/**
 * 회전을 나타내는 단위 쿼터니언이다. x, y, z는 회전축 방향 성분이고 w는 회전 각도의 절반에 대한 cos이다.
 * 기본값은 회전 없음이다.
 */
struct Quaternion
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float w = 1.0f;

	/** 모든 성분이 정확히 같으면 true다. q와 -q는 같은 회전이지만 다르다고 본다. NaN이 있으면 항상 false다. */
	bool operator==(const Quaternion& other) const = default;

	/** 오일러 각으로 만든다. EulerAngles와 같이 roll(Z), pitch(X), yaw(Y) 순서로 적용한다. */
	static Quaternion CreateFromEulerAngles(const EulerAngles& angles);

	/**
	 * 회전 행렬(각 행이 길이 1인 회전된 X, Y, Z 축)로 만든다. Matrix4x4::CreateFromQuaternion의 반대다.
	 * 크기나 거울이 섞이지 않은 행렬을 넣어야 하며, 마지막 행의 이동 성분은 쓰지 않는다.
	 */
	static Quaternion CreateFromRotationMatrix(const Matrix4x4& rotation);

	/**
	 * 로컬 +Z가 forward, 로컬 +Y가 up 쪽을 향하는 회전을 만든다. up은 forward와 직각이 되게 다듬는다.
	 * forward가 0이거나 up이 forward와 평행하면 nullopt를 반환한다.
	 */
	static std::optional<Quaternion> CreateFromLookRotation(const Vector3& forward, const Vector3& up);

	/**
	 * 도 단위 오일러 각으로 바꾼다. pitch는 -90~90, yaw와 roll은 -180~180 범위로 나오므로
	 * CreateFromEulerAngles에 넣은 값과 같은 회전을 나타내는 다른 각도일 수 있다.
	 * pitch가 90도나 -90도에 가까우면 yaw와 roll을 구분할 수 없어 roll을 0으로 두고 남은 회전을 yaw로 돌려준다.
	 */
	EulerAngles ToEulerAngles() const;

	/** 반대 회전을 반환한다. 단위 쿼터니언이라 켤레(x, y, z의 부호를 뒤집은 값)와 같다. */
	Quaternion GetInverse() const;

	/**
	 * 단위 쿼터니언 from에서 to까지 짧은 쪽 경로를 같은 각속도로 alpha 비율만큼 돈 회전을 반환한다.
	 * alpha가 0이면 from, 1이면 to와 같은 회전이며 결과는 길이 1이다.
	 */
	static Quaternion Slerp(const Quaternion& from, const Quaternion& to, float alpha);
};
