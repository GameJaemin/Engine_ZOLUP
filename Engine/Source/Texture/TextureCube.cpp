#include "TextureCube.h"

#include <utility>

TextureCube::TextureCube(std::string newName, std::string newPath)
	: Asset(std::move(newName), std::move(newPath))
{
}

bool TextureCube::Initialize(TexturePixelData&& newData)
{
	if (data.format != TextureFormat::Unknown) { return false; }
	// 면이 6개면 IsValid가 가로와 세로가 같은지도 확인한다.
	if (newData.faceCount != 6 || !newData.IsValid()) { return false; }

	data = std::move(newData);
	return true;
}
