#pragma once

#include "Core/Math/Vector3.h"

#include <cstdint>

/** 큐브 맵의 면 좌표와 월드 방향 사이의 계산만 둔다. 에셋(TextureCube)과 무관하다. */
namespace CubemapUtility
{
	/** 큐브의 한 면과 그 면 안의 위치다. */
	struct CubeFaceUV
	{
		// +X, -X, +Y, -Y, +Z, -Z 순서의 면 번호(0~5)다.
		std::uint32_t face = 0;
		// 면 안의 위치다. 0~1이며 u는 왼쪽, v는 위쪽이 0이다. 텍셀 번호가 아니라 비율이라 면 크기와 밉에 상관없다.
		float u = 0.0f;
		float v = 0.0f;
	};

	/**
	 * 큐브의 face 면에서 텍셀 (x, y)의 중심이 가리키는 월드 방향(단위 벡터)을 반환한다.
	 * face 순서는 +X, -X, +Y, -Y, +Z, -Z(TexturePixelData와 같다)이고 y는 위쪽 행이 0이다.
	 * 면 방향은 D3D 큐브 텍스처 규칙을 따른다. face가 6 이상이거나 x, y가 size 이상이면 영벡터를 반환한다.
	 */
	Vector3 GetTexelDirection(std::uint32_t face, std::uint32_t x, std::uint32_t y, std::uint32_t size);

	/**
	 * face 면의 위치 (s, t)가 가리키는 월드 방향을 반환한다. s는 오른쪽, t는 아래쪽이 +이고 면 안은 -1~1이다.
	 * 면 밖 값도 받으며 길이는 1이 아니다. face가 6 이상이면 영벡터다.
	 */
	Vector3 GetFaceDirection(std::uint32_t face, float s, float t);

	/** 한 변 size인 큐브 면의 텍셀 (x, y)가 단위 구에서 차지하는 입체각이다. 6면의 모든 텍셀을 더하면 4 * Pi다. 범위 밖이면 0이다. */
	float GetTexelSolidAngle(std::uint32_t x, std::uint32_t y, std::uint32_t size);

	/**
	 * direction이 가리키는 면과 면 안의 위치를 반환한다. GetTexelDirection과 같은 면 규칙이며 길이는 1이 아니어도 된다.
	 * 영벡터나 NaN이 있으면 +X 면 가운데를 반환한다.
	 */
	CubeFaceUV DirectionToFaceUV(const Vector3& direction);
}
