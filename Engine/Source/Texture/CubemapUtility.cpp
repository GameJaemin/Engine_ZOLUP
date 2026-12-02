#include "CubemapUtility.h"

#include <cmath>

namespace
{
	/** 면 가운데 (0, 0)부터 (x, y)까지의 직사각형이 단위 구에서 차지하는 입체각이다. x나 y가 음수면 부호도 바뀐다. 네 모서리 값을 더하고 빼면 임의의 직사각형의 입체각이 된다. */
	float GetSphereQuadrantArea(float x, float y)
	{
		return std::atan2(x * y, std::sqrt(x * x + y * y + 1.0f));
	}
}

Vector3 CubemapUtility::GetTexelDirection(std::uint32_t face, std::uint32_t x, std::uint32_t y, std::uint32_t size)
{
	if (face >= 6 || x >= size || y >= size) { return Vector3{}; }

	// 텍셀 중심을 면 위의 -1~1 좌표로 바꾼다. s는 오른쪽, t는 아래쪽이 +다.
	const float s = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(size) - 1.0f;
	const float t = 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(size) - 1.0f;

	// 큐브 표면의 점이라 길이가 1~1.73이다. 방향만 남기려고 길이 1로 만든다.
	return GetFaceDirection(face, s, t).Normalized();
}

Vector3 CubemapUtility::GetFaceDirection(std::uint32_t face, float s, float t)
{
	// 큐브 안에서 그 면을 바라볼 때 이미지의 오른쪽(+s)과 아래쪽(+t)이 가리키는 월드 축에 s, t를 넣는다.
	// 이웃한 두 면은 경계에서 같은 방향이 된다. 예: +Z의 오른쪽 끝(s = 1)과 +X의 왼쪽 끝(s = -1)은 둘 다 (1, -t, 1)이다.
	switch (face)
	{
	case 0: return Vector3{ 1.0f, -t, -s };
	case 1: return Vector3{ -1.0f, -t, s };
	case 2: return Vector3{ s, 1.0f, t };
	case 3: return Vector3{ s, -1.0f, -t };
	case 4: return Vector3{ s, -t, 1.0f };
	case 5: return Vector3{ -s, -t, -1.0f };
	default: return Vector3{};
	}
}

float CubemapUtility::GetTexelSolidAngle(std::uint32_t x, std::uint32_t y, std::uint32_t size)
{
	if (x >= size || y >= size) { return 0.0f; }

	// 텍셀의 네 모서리를 면 위 -1~1 좌표로 구한다. 텍셀 한 칸의 폭은 2 / size다.
	const float texelWidth = 2.0f / static_cast<float>(size);
	const float x0 = static_cast<float>(x) * texelWidth - 1.0f;
	const float y0 = static_cast<float>(y) * texelWidth - 1.0f;
	const float x1 = x0 + texelWidth;
	const float y1 = y0 + texelWidth;

	// 원점 쪽 모서리부터 잰 넓이를 포함 배제로 더하고 빼 이 텍셀 한 칸의 넓이만 남긴다. 6면이 대칭이라 면 번호는 필요 없다.
	return GetSphereQuadrantArea(x0, y0) - GetSphereQuadrantArea(x0, y1) - GetSphereQuadrantArea(x1, y0) + GetSphereQuadrantArea(x1, y1);
}

CubemapUtility::CubeFaceUV CubemapUtility::DirectionToFaceUV(const Vector3& direction)
{
	const float absX = std::abs(direction.x);
	const float absY = std::abs(direction.y);
	const float absZ = std::abs(direction.z);

	// 절댓값이 가장 큰 축의 면을 지난다. 크기가 같은 경계는 X, Y, Z 순서로 고른다(두 면의 경계라 어느 쪽이든 같은 위치다).
	// GetTexelDirection의 면 표를 그 축 값이 1이 되게 나눠 s, t를 되찾는다.
	CubeFaceUV result;
	float major = 0.0f;
	float s = 0.0f;
	float t = 0.0f;
	if (absX >= absY && absX >= absZ)
	{
		major = absX;
		result.face = direction.x >= 0.0f ? 0u : 1u;
		s = direction.x >= 0.0f ? -direction.z : direction.z;
		t = -direction.y;
	}
	else if (absY >= absZ)
	{
		major = absY;
		result.face = direction.y >= 0.0f ? 2u : 3u;
		s = direction.x;
		t = direction.y >= 0.0f ? direction.z : -direction.z;
	}
	else
	{
		major = absZ;
		result.face = direction.z >= 0.0f ? 4u : 5u;
		s = direction.z >= 0.0f ? direction.x : -direction.x;
		t = -direction.y;
	}

	// 영벡터는 나눌 수 없고, NaN은 비교가 모두 거짓이라 여기서 함께 걸러진다.
	if (!(major > 0.0f))
	{
		return CubeFaceUV{ 0u, 0.5f, 0.5f };
	}

	// -1~1의 s, t를 0~1로 바꾼다.
	result.u = 0.5f * (s / major + 1.0f);
	result.v = 0.5f * (t / major + 1.0f);
	return result;
}
