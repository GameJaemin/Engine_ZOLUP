#pragma once

#include "Asset.h"
#include "Texture/TexturePixelData.h"

#include <cstdint>
#include <string>

/** 면이 6개(+X, -X, +Y, -Y, +Z, -Z)인 정사각형 큐브 텍스처다. 밉 체인을 가질 수 있다. */
class TextureCube : public Asset
{
public:
	/** UTF-8 이름과 저장소 루트 기준 상대 경로를 받는다. 파일 없이 생성하면 빈 경로를 사용한다. */
	TextureCube(std::string newName, std::string newPath);

public:
	/**
	 * 면이 6개인 픽셀 데이터의 소유권을 가져와 한 번 초기화한다.
	 * 이미 초기화했거나 데이터가 유효하지 않으면 TextureCube와 newData를 변경하지 않고 false를 반환한다.
	 */
	bool Initialize(TexturePixelData&& newData);

	// 밉 0 한 면의 한 변 길이다.
	std::uint32_t GetSize() const { return data.width; }
	TextureFormat GetFormat() const { return data.format; }
	std::uint32_t GetMipLevels() const { return data.mipLevels; }
	const TexturePixelData& GetPixelData() const { return data; }

private:
	// 초기화 전에는 형식이 Unknown이고 크기가 0이다. 초기화 후에는 IsValid이고 면이 6개다.
	TexturePixelData data;
};
