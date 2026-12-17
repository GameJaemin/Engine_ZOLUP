#include "TexturePixelData.h"

#include <DirectXPackedVector.h>

#include <algorithm>
#include <cstring>
#include <limits>

namespace
{
	/** 밉 0 크기에서 가로와 세로가 모두 1이 될 때까지 절반으로 줄여 가며 만들 수 있는 밉 수다. */
	std::uint32_t GetMaxMipLevels(std::uint32_t width, std::uint32_t height)
	{
		std::uint32_t extent = (std::max)(width, height);
		std::uint32_t levels = 1;
		while (extent > 1)
		{
			extent >>= 1;
			++levels;
		}
		return levels;
	}

	// 블록 압축 형식의 블록 한 변 텍셀 수다.
	constexpr std::uint32_t BlockSize = 4;

	/** 블록 압축 형식에서 4x4 블록 하나의 바이트 수다. 블록 압축 형식이 아니면 0이다. */
	std::uint32_t GetTextureFormatBytesPerBlock(TextureFormat format)
	{
		switch (format)
		{
		case TextureFormat::BC7UNorm:
		case TextureFormat::BC7SRGB:
			return 16;
		default:
			return 0;
		}
	}

	/**
	 * 면 하나 안에서 mip 한 장의 크기와 바이트 수를 계산한다. offset은 0으로 둔다.
	 * mip은 GetMaxMipLevels 미만이어야 한다. 형식을 모르거나 행 바이트 수가 uint32를,
	 * 전체 바이트 수가 size_t를 넘으면 false다.
	 */
	bool GetMipLayout(TextureFormat format, std::uint32_t width, std::uint32_t height, std::uint32_t mip, TextureSubresourceLayout& outLayout)
	{
		const std::uint32_t mipWidth = (std::max)(1u, width >> mip);
		const std::uint32_t mipHeight = (std::max)(1u, height >> mip);

		// 압축하지 않은 형식은 픽셀 하나가, 블록 압축 형식은 4x4 블록 하나가 저장 단위다.
		// 4보다 작은 밉(2x2, 1x1)도 블록 하나를 차지한다.
		std::uint64_t unitsPerRow = mipWidth;
		std::uint64_t rowCount = mipHeight;
		std::uint32_t bytesPerUnit = GetTextureFormatBytesPerPixel(format);
		if (IsBlockCompressedTextureFormat(format))
		{
			unitsPerRow = (static_cast<std::uint64_t>(mipWidth) + BlockSize - 1) / BlockSize;
			rowCount = (static_cast<std::uint64_t>(mipHeight) + BlockSize - 1) / BlockSize;
			bytesPerUnit = GetTextureFormatBytesPerBlock(format);
		}
		if (bytesPerUnit == 0) { return false; }

		const std::uint64_t rowPitch = unitsPerRow * bytesPerUnit;
		if (rowPitch > (std::numeric_limits<std::uint32_t>::max)()) { return false; }
		if (rowCount > (std::numeric_limits<std::size_t>::max)() / rowPitch) { return false; }

		outLayout.offset = 0;
		outLayout.width = mipWidth;
		outLayout.height = mipHeight;
		outLayout.rowPitch = static_cast<std::uint32_t>(rowPitch);
		outLayout.size = static_cast<std::size_t>(rowPitch * rowCount);
		return true;
	}

	/** 면 하나에서 밉 0부터 mipCount장의 바이트 수를 더한다. 계산할 수 없거나 size_t를 넘으면 false다. */
	bool GetMipChainSize(const TexturePixelData& data, std::uint32_t mipCount, std::size_t& outSize)
	{
		std::size_t total = 0;
		for (std::uint32_t mip = 0; mip < mipCount; ++mip)
		{
			TextureSubresourceLayout layout;
			if (!GetMipLayout(data.format, data.width, data.height, mip, layout)) { return false; }
			const std::size_t remainingCapacity = (std::numeric_limits<std::size_t>::max)() - total;
			if (layout.size > remainingCapacity) { return false; }
			total += layout.size;
		}
		outSize = total;
		return true;
	}
}

bool TexturePixelData::IsValid() const
{
	const bool isBlockCompressed = IsBlockCompressedTextureFormat(format);
	if (GetTextureFormatBytesPerPixel(format) == 0 && !isBlockCompressed) { return false; }
	if (width == 0 || height == 0) { return false; }
	// D3D12는 블록 압축 텍스처의 밉 0 크기가 블록 크기의 배수이길 요구한다.
	if (isBlockCompressed && (width % BlockSize != 0 || height % BlockSize != 0)) { return false; }
	if (mipLevels == 0 || mipLevels > GetMaxMipLevels(width, height)) { return false; }
	if (faceCount != 1 && faceCount != 6) { return false; }
	if (faceCount == 6 && width != height) { return false; }

	std::size_t faceSize = 0;
	if (!GetMipChainSize(*this, mipLevels, faceSize)) { return false; }
	if (faceSize > (std::numeric_limits<std::size_t>::max)() / faceCount) { return false; }
	return pixels.size() == faceSize * faceCount;
}

bool TexturePixelData::GetSubresourceLayout(std::uint32_t face, std::uint32_t mip, TextureSubresourceLayout& outLayout) const
{
	if (!IsValid() || face >= faceCount || mip >= mipLevels) { return false; }

	// IsValid가 모든 밉과 전체 크기의 넘침을 이미 확인했으므로 아래 계산은 실패하지 않는다.
	std::size_t faceSize = 0;
	std::size_t mipOffset = 0;
	TextureSubresourceLayout layout;
	if (!GetMipChainSize(*this, mipLevels, faceSize) ||
		!GetMipChainSize(*this, mip, mipOffset) ||
		!GetMipLayout(format, width, height, mip, layout))
	{
		return false;
	}

	// 앞 면들의 전체 밉 체인 다음에, 이 면의 앞쪽 밉들을 건너뛴 위치다.
	layout.offset = faceSize * face + mipOffset;
	outLayout = layout;
	return true;
}

std::uint32_t GetTextureFormatBytesPerPixel(TextureFormat format)
{
	switch (format)
	{
	case TextureFormat::RGBA8UNorm:
	case TextureFormat::RGBA8SRGB:
		return 4;
	case TextureFormat::RGBA16Float:
		return 8;
	case TextureFormat::RGBA32Float:
		return 16;
	default:
		return 0;
	}
}

bool IsBlockCompressedTextureFormat(TextureFormat format)
{
	return GetTextureFormatBytesPerBlock(format) != 0;
}

TextureColorSpace GetTextureFormatColorSpace(TextureFormat format)
{
	switch (format)
	{
	case TextureFormat::RGBA8SRGB:
	case TextureFormat::BC7SRGB:
		return TextureColorSpace::SRGB;
	default:
		return TextureColorSpace::Linear;
	}
}

TextureFormat GetRGBA8TextureFormat(TextureColorSpace colorSpace)
{
	return colorSpace == TextureColorSpace::SRGB ? TextureFormat::RGBA8SRGB : TextureFormat::RGBA8UNorm;
}

void WriteRGBA16FloatTexel(std::byte* destination, float red, float green, float blue)
{
	// half의 최댓값이다. 이보다 크면 XMConvertFloatToHalf가 무한대로 바꾸므로 먼저 자른다.
	constexpr float maxHalf = 65504.0f;
	const DirectX::PackedVector::HALF texel[4] = {
		DirectX::PackedVector::XMConvertFloatToHalf(std::clamp(red, 0.0f, maxHalf)),
		DirectX::PackedVector::XMConvertFloatToHalf(std::clamp(green, 0.0f, maxHalf)),
		DirectX::PackedVector::XMConvertFloatToHalf(std::clamp(blue, 0.0f, maxHalf)),
		DirectX::PackedVector::XMConvertFloatToHalf(1.0f)
	};
	std::memcpy(destination, texel, sizeof(texel));
}
