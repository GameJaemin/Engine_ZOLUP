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
	RGBA32Float,
	// 4x4 텍셀 블록 하나가 16바이트인 블록 압축 형식이다.
	BC7UNorm,
	BC7SRGB
};

/**
 * 텍스처를 읽을 때 색 값을 어떻게 해석할지 정하는 요청이다. 저장 형식(TextureFormat)과 별개다.
 * 색(baseColor, 발광, UI)은 SRGB, 노멀과 ORM 같은 데이터는 Linear다.
 */
enum class TextureColorSpace
{
	Linear,
	SRGB
};

/** 픽셀 배열 안에서 서브리소스(면 하나의 밉 하나) 한 장의 위치와 크기다. */
struct TextureSubresourceLayout
{
	// pixels 처음부터의 바이트 위치다.
	std::size_t offset = 0;
	// 이 밉의 픽셀 단위 크기다.
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	// 한 행의 바이트 수다. 블록 압축 형식은 블록 한 행(텍셀 4줄)의 바이트 수다. 행 사이 여백은 없다.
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
	 * 블록 압축 형식이면 밉 0의 가로와 세로가 4의 배수여야 한다. 밉 0의 행 바이트 수는 uint32 범위 안이어야 한다.
	 */
	bool IsValid() const;

	/** IsValid인 데이터에서 face, mip의 배치를 계산한다. 범위를 벗어나거나 유효하지 않으면 false이고 outLayout은 바꾸지 않는다. */
	bool GetSubresourceLayout(std::uint32_t face, std::uint32_t mip, TextureSubresourceLayout& outLayout) const;
};

/** 픽셀 하나의 바이트 수다. Unknown과 블록 압축 형식이면 0이다. */
std::uint32_t GetTextureFormatBytesPerPixel(TextureFormat format);

/** 4x4 텍셀 블록 단위로 저장하는 형식이면 true다. */
bool IsBlockCompressedTextureFormat(TextureFormat format);

/** 형식의 색 공간이다. RGBA8SRGB와 BC7SRGB는 SRGB이고 나머지(Unknown 포함)는 Linear다. */
TextureColorSpace GetTextureFormatColorSpace(TextureFormat format);

/** 색 공간에 맞는 RGBA8 형식이다. 이미지 파일을 디코딩한 픽셀의 형식으로 쓴다. */
TextureFormat GetRGBA8TextureFormat(TextureColorSpace colorSpace);

/** RGBA16Float 텍셀 하나(8바이트)를 destination에 쓴다. 색은 0~65504로 자르고 알파는 1이다. */
void WriteRGBA16FloatTexel(std::byte* destination, float red, float green, float blue);
