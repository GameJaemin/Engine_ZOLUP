#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

enum class TextureFormat
{
	Unknown,
	RGBA8UNorm,
	RGBA8SRGB,
	RGBA16Float,
	RGBA32Float
};

/** 픽셀 배열 안에서 서브리소스(면 하나의 밉 하나) 한 장의 위치와 크기다. */
struct TextureSubresourceLayout
{
	// pixels 처음부터의 바이트 위치다.
	std::size_t offset = 0;
	// 이 밉의 픽셀 단위 크기다.
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	// 한 행의 바이트 수다. 행 사이 여백은 없다.
	std::uint32_t rowPitch = 0;
	// 이 서브리소스 전체의 바이트 수다.
	std::size_t size = 0;
};

/**
 * 면과 밉 체인을 포함한 텍스처 픽셀 전체를 소유한다.
 * 배치는 면 0의 밉 0, 밉 1, ..., 면 1의 밉 0 순서다(D3D 서브리소스 순서).
 * 밉 n의 크기는 max(1, 밉 0 크기 >> n)이다.
 */
struct TexturePixelData
{
	TextureFormat format = TextureFormat::Unknown;
	// 밉 0의 픽셀 단위 크기다.
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t mipLevels = 1;
	// 2D는 1, 큐브는 6(+X, -X, +Y, -Y, +Z, -Z)이다.
	std::uint32_t faceCount = 1;
	std::vector<std::byte> pixels;

	/**
	 * 형식, 크기, 밉 수, 면 수, 픽셀 바이트 수가 서로 맞으면 true다.
	 * 밉 수는 1 이상이고 1x1까지 줄인 밉 수 이하다. 면이 6이면 가로와 세로가 같아야 한다.
	 * 밉 0의 행 바이트 수는 uint32 범위 안이어야 한다.
	 */
	bool IsValid() const;

	/** IsValid인 데이터에서 face, mip의 배치를 계산한다. 범위를 벗어나거나 유효하지 않으면 false이고 outLayout은 바꾸지 않는다. */
	bool GetSubresourceLayout(std::uint32_t face, std::uint32_t mip, TextureSubresourceLayout& outLayout) const;
};

/** 픽셀 하나의 바이트 수다. Unknown이면 0이다. */
std::uint32_t GetTextureFormatBytesPerPixel(TextureFormat format);

/** RGBA16Float 텍셀 하나(8바이트)를 destination에 쓴다. 색은 0~65504로 자르고 알파는 1이다. */
void WriteRGBA16FloatTexel(std::byte* destination, float red, float green, float blue);
