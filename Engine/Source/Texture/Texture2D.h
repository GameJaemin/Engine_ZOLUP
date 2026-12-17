#pragma once

#include "Asset.h"
#include "Texture/TexturePixelData.h"

#include <cstdint>
#include <string>

struct Image;

/** 면이 1개인 2D 텍스처다. 밉 체인을 가질 수 있다. */
class Texture2D : public Asset
{
public:
	/** UTF-8 이름과 저장소 루트 기준 상대 경로를 받는다. 파일 없이 생성하면 빈 경로를 사용한다. */
	Texture2D(std::string newName, std::string newPath);

public:
	/**
	 * RGBA8 이미지의 픽셀 소유권을 가져와 밉 1장인 텍스처로 한 번 초기화한다.
	 * 이미 초기화했거나 입력이 유효하지 않으면 Texture2D와 image를 변경하지 않고 false를 반환한다.
	 */
	bool Initialize(Image&& image, TextureFormat pixelFormat);

	/**
	 * 면이 1개인 픽셀 데이터의 소유권을 가져와 한 번 초기화한다.
	 * 이미 초기화했거나 데이터가 유효하지 않으면 Texture2D와 newData를 변경하지 않고 false를 반환한다.
	 */
	bool Initialize(TexturePixelData&& newData);

	/**
	 * 색 공간만 정하고 픽셀은 비운 Missing 텍스처로 만든다. 같은 파일도 색 공간이 다르면 다른 텍스처라서, 다시 저장하려면 색 공간을 알아야 한다.
	 * AssetManager::GetMissingAsset만 부른다. 이미 초기화했으면 바꾸지 않고 false를 반환한다.
	 */
	bool InitializeMissing(TextureColorSpace colorSpace);

	// 크기는 밉 0 기준이다.
	std::uint32_t GetWidth() const { return data.width; }
	std::uint32_t GetHeight() const { return data.height; }
	// 픽셀이 저장된 형식이다. 같은 파일이라도 캐시 유무에 따라 RGBA8 또는 BC7이 될 수 있다.
	TextureFormat GetFormat() const { return data.format; }
	// 읽을 때 요청한 색 공간이다. 저장 형식에서 구하며, 경로와 함께 이 텍스처의 정체성이 된다.
	TextureColorSpace GetColorSpace() const { return GetTextureFormatColorSpace(data.format); }
	std::uint32_t GetMipLevels() const { return data.mipLevels; }
	const TexturePixelData& GetPixelData() const { return data; }

private:
	// 초기화 전에는 형식이 Unknown이고 크기가 0이다. 초기화 후에는 IsValid이고 면이 1개다.
	TexturePixelData data;
};
