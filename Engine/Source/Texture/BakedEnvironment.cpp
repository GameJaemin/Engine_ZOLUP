#include "BakedEnvironment.h"

#include <utility>

namespace
{
	/** IBL 큐브로 쓸 수 있는 RGBA16Float 6면 데이터인지 확인한다. 면이 6개면 IsValid가 가로와 세로가 같은지도 확인한다. */
	bool IsHalfFloatCube(const TexturePixelData& data)
	{
		return data.format == TextureFormat::RGBA16Float && data.faceCount == 6 && data.IsValid();
	}
}

BakedEnvironment::BakedEnvironment(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

bool BakedEnvironment::Initialize(TexturePixelData&& newSpecular, TexturePixelData&& newDiffuse)
{
	if (specular.format != TextureFormat::Unknown) { return false; }
	// 셰이더가 확산 큐브를 가장 작은 밉으로 읽으므로 밉이 1개여야 모든 방향의 값이 쓰인다.
	if (!IsHalfFloatCube(newSpecular) || !IsHalfFloatCube(newDiffuse) || newDiffuse.mipLevels != 1) { return false; }

	specular = std::move(newSpecular);
	diffuse = std::move(newDiffuse);
	return true;
}
