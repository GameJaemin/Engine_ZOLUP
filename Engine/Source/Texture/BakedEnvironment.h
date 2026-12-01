#pragma once

#include "Asset.h"
#include "Texture/TexturePixelData.h"

#include <string>

/** 원본 환경 큐브 하나에서 구운 IBL 큐브 두 장이다. SetLayerIBL의 specular와 diffuse에 쓴다. */
class BakedEnvironment : public Asset
{
public:
	/** UTF-8 이름과 저장소 루트 기준 상대 경로를 받는다. 구운 파일이 없으면 빈 경로를 사용한다. */
	BakedEnvironment(std::string newName, std::string newPath);

public:
	/**
	 * 두 큐브를 받는다. 둘 다 유효한 RGBA16Float 6면이어야 하고 diffuse는 밉 1개여야 한다.
	 * 조건이 안 맞거나 이미 초기화했으면 false이고 아무것도 바꾸지 않는다.
	 */
	bool Initialize(TexturePixelData&& newSpecular, TexturePixelData&& newDiffuse);

	/** 반사 큐브다. 밉 m의 거칠기는 m / (밉 수 - 1)이다. */
	const TexturePixelData& GetSpecular() const { return specular; }

	/** 확산 큐브다. 밉 1개이고 방향마다 반구 하늘빛의 cos 가중 평균이다. */
	const TexturePixelData& GetDiffuse() const { return diffuse; }

private:
	// 초기화 전에는 둘 다 형식이 Unknown이고 크기가 0이다.
	TexturePixelData specular;
	TexturePixelData diffuse;
};
