#include "Texture2D.h"

#include "Image/Image.h"

#include <utility>

Texture2D::Texture2D(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

bool Texture2D::Initialize(Image&& image, TextureFormat pixelFormat)
{
	// Image는 RGBA8 픽셀만 담는다.
	const bool isSupportedFormat = pixelFormat == TextureFormat::RGBA8UNorm || pixelFormat == TextureFormat::RGBA8SRGB;
	if (!isSupportedFormat) { return false; }

	TexturePixelData newData;
	newData.format = pixelFormat;
	newData.width = image.width;
	newData.height = image.height;
	newData.pixels = std::move(image.pixels);

	// 실패하면 newData가 그대로 남으므로 픽셀을 image에 되돌려 입력을 바꾸지 않은 상태로 만든다.
	if (!Initialize(std::move(newData)))
	{
		image.pixels = std::move(newData.pixels);
		return false;
	}
	return true;
}

bool Texture2D::Initialize(TexturePixelData&& newData)
{
	if (data.format != TextureFormat::Unknown) { return false; }
	if (newData.faceCount != 1 || !newData.IsValid()) { return false; }

	data = std::move(newData);
	return true;
}

bool Texture2D::InitializeMissing(TextureColorSpace colorSpace)
{
	if (data.format != TextureFormat::Unknown) { return false; }
	// 픽셀은 없지만 GetColorSpace가 요청을 돌려주도록 그 색 공간의 RGBA8 형식을 담는다.
	data.format = GetRGBA8TextureFormat(colorSpace);
	MarkMissing();
	return true;
}
