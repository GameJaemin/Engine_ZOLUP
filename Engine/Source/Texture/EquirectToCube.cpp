#include "EquirectToCube.h"

#include "Core/Log.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "Texture/CubemapUtility.h"
#include "Texture/TexturePixelData.h"

#include <DirectXPackedVector.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <span>
#include <utility>

namespace
{
	/**
	 * 단위 방향을 equirect 이미지 좌표로 바꾼다.
	 * u는 0~1이고 가운데(0.5)가 +Z, 0.75가 +X, 양 끝(0과 1)이 -Z다. v는 0~1이고 0이 맨 위 행(+Y)이다.
	 */
	Vector2 DirectionToEquirectUV(const Vector3& direction)
	{
		// 경도: +Z에서 +X 쪽으로 돈 각도(-Pi~Pi)를 0~1로 옮긴다.
		const float u = 0.5f + std::atan2(direction.x, direction.z) / (2.0f * Math::Pi);
		// 위도: +Y와 이루는 각도(0~Pi)다. 반올림으로 y가 1을 조금 넘으면 acos가 NaN이 되므로 범위를 제한한다.
		const float v = std::acos(std::clamp(direction.y, -1.0f, 1.0f)) / Math::Pi;
		return Vector2{ u, v };
	}

	/**
	 * equirect 이미지의 (u, v) 위치 색을 주변 4픽셀의 bilinear 보간으로 읽어 outRGB에 담는다.
	 * equirect는 유효한 RGBA32Float, 면 1개, 밉 1장이어야 한다(호출하는 쪽이 확인한다).
	 * 가로는 양 끝이 이어지고 세로는 맨 위와 맨 아래 행에서 멈춘다.
	 */
	void SampleEquirectBilinear(const TexturePixelData& equirect, Vector2 uv, std::span<float, 3> outRGB)
	{
		const std::int64_t width = equirect.width;
		const std::int64_t height = equirect.height;

		// 픽셀 i의 중심은 uv로 (i + 0.5) / width다. 0.5를 빼서 정수 위치가 픽셀 중심이 되게 한다.
		const float pixelX = uv.x * static_cast<float>(width) - 0.5f;
		const float pixelY = uv.y * static_cast<float>(height) - 0.5f;
		const float floorX = std::floor(pixelX);
		const float floorY = std::floor(pixelY);

		// 왼쪽 위 픽셀에서 오른쪽, 아래쪽으로 얼마나 갔는지(0~1)다. 섞는 비율이 된다.
		const float weightX = pixelX - floorX;
		const float weightY = pixelY - floorY;

		// 가로는 360도가 이어지므로 범위를 벗어나면 반대쪽 끝으로 넘긴다. 음수 나머지를 피하려고 width를 더한다.
		const std::int64_t x0 = (static_cast<std::int64_t>(floorX) % width + width) % width;
		const std::int64_t x1 = (x0 + 1) % width;
		// 세로는 극점에서 끝나므로 맨 위와 맨 아래 행에 고정한다.
		const std::int64_t y0 = std::clamp<std::int64_t>(static_cast<std::int64_t>(floorY), 0, height - 1);
		const std::int64_t y1 = std::clamp<std::int64_t>(static_cast<std::int64_t>(floorY) + 1, 0, height - 1);

		// 픽셀 (x, y)의 RGB를 읽는다. std::byte 배열을 float로 바꿔 읽지 않고 바이트를 복사한다(strict aliasing).
		const auto readPixel = [&equirect, width](std::int64_t x, std::int64_t y, float (&outPixel)[3])
		{
			const std::size_t offset = static_cast<std::size_t>(y * width + x) * 4 * sizeof(float);
			std::memcpy(outPixel, equirect.pixels.data() + offset, 3 * sizeof(float));
		};

		float topLeft[3];
		float topRight[3];
		float bottomLeft[3];
		float bottomRight[3];
		readPixel(x0, y0, topLeft);
		readPixel(x1, y0, topRight);
		readPixel(x0, y1, bottomLeft);
		readPixel(x1, y1, bottomRight);

		// 위 두 픽셀과 아래 두 픽셀을 각각 가로로 섞은 뒤 그 둘을 세로로 섞는다.
		for (std::size_t channel = 0; channel < 3; ++channel)
		{
			const float top = topLeft[channel] + (topRight[channel] - topLeft[channel]) * weightX;
			const float bottom = bottomLeft[channel] + (bottomRight[channel] - bottomLeft[channel]) * weightX;
			outRGB[channel] = top + (bottom - top) * weightY;
		}
	}
}

std::uint32_t GetEquirectCubeFaceSize(std::uint32_t equirectWidth)
{
	// Unreal의 ComputeLongLatCubemapExtents와 같은 규칙이다. 면 가운데 기준 밀도(너비 / 4)의 두 배로 촘촘하게 잡는다.
	constexpr std::uint32_t minFaceSize = 32;
	// RGBA16Float 큐브가 CPU와 GPU에 각각 192MB다. 4k equirect를 줄이지 않고 받는 크기다.
	constexpr std::uint32_t maxFaceSize = 2048;

	// 너비 / 2가 32 이하면 32로 올린다. bit_floor에 0이 들어가지 않게도 한다.
	const std::uint32_t halfWidth = equirectWidth / 2;
	if (halfWidth <= minFaceSize) { return minFaceSize; }

	// 밉을 만들 때 크기가 매번 정확히 절반이 되도록 2의 거듭제곱으로 내린다.
	return (std::min)(std::bit_floor(halfWidth), maxFaceSize);
}

bool ConvertEquirectToCube(const TexturePixelData& equirect, std::uint32_t faceSize, TexturePixelData& outCube)
{
	// 아래 반복문과 SampleEquirectBilinear가 전제로 하는 조건을 한 번만 확인한다.
	const bool isSupportedSource = equirect.IsValid() && equirect.format == TextureFormat::RGBA32Float
		&& equirect.faceCount == 1 && equirect.mipLevels == 1;
	if (!isSupportedSource)
	{
		Log::Write(LogLevel::Error, "EquirectToCube", "Equirect source must be valid RGBA32Float with one face and one mip");
		return false;
	}

	// D3D12 큐브 텍스처의 한 변 최대 길이다. 배열 크기 계산이 size_t를 넘지 않게도 한다.
	constexpr std::uint32_t maxFaceSize = 16384;
	if (faceSize == 0 || faceSize > maxFaceSize)
	{
		Log::Write(LogLevel::Error, "EquirectToCube", std::format("Invalid cube face size {}", faceSize));
		return false;
	}

	// RGBA16Float는 픽셀당 half 4개, 8바이트다.
	constexpr std::size_t bytesPerPixel = 4 * sizeof(DirectX::PackedVector::HALF);
	TexturePixelData cube;
	cube.format = TextureFormat::RGBA16Float;
	cube.width = faceSize;
	cube.height = faceSize;
	cube.mipLevels = 1;
	cube.faceCount = 6;
	cube.pixels.resize(static_cast<std::size_t>(faceSize) * faceSize * 6 * bytesPerPixel);

	for (std::uint32_t face = 0; face < 6; ++face)
	{
		// 면의 시작 위치는 면마다 한 번만 구한다. 배열 크기를 맞춰 두었으므로 내용이 비어 있어도 계산된다.
		TextureSubresourceLayout faceLayout;
		if (!cube.GetSubresourceLayout(face, 0, faceLayout))
		{
			Log::Write(LogLevel::Error, "EquirectToCube", "Failed to compute cube face layout");
			return false;
		}

		for (std::uint32_t y = 0; y < faceSize; ++y)
		{
			for (std::uint32_t x = 0; x < faceSize; ++x)
			{
				// 텍셀 방향 -> equirect 좌표 -> 색 순서로 구한다.
				const Vector3 direction = CubemapUtility::GetTexelDirection(face, x, y, faceSize);
				float rgb[3];
				SampleEquirectBilinear(equirect, DirectionToEquirectUV(direction), rgb);

				const std::size_t offset = faceLayout.offset + (static_cast<std::size_t>(y) * faceSize + x) * bytesPerPixel;
				WriteRGBA16FloatTexel(cube.pixels.data() + offset, rgb[0], rgb[1], rgb[2]);
			}
		}
	}

	// 모두 채운 뒤에만 결과를 넘겨, 실패하면 outCube가 그대로 남게 한다.
	if (!cube.IsValid())
	{
		Log::Write(LogLevel::Error, "EquirectToCube", "Converted cube pixel data is invalid");
		return false;
	}
	outCube = std::move(cube);
	return true;
}
