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

	// 크기는 밉 0 기준이다.
	std::uint32_t GetWidth() const { return data.width; }
	std::uint32_t GetHeight() const { return data.height; }
	TextureFormat GetFormat() const { return data.format; }
	std::uint32_t GetMipLevels() const { return data.mipLevels; }
	const TexturePixelData& GetPixelData() const { return data; }

private:
	// 초기화 전에는 형식이 Unknown이고 크기가 0이다. 초기화 후에는 IsValid이고 면이 1개다.
	TexturePixelData data;
};
