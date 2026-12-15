#pragma once

#include "Asset.h"
#include "Core/Math/Vector2.h"

#include <memory>
#include <string>

class Texture2D;

/** 텍스처 한 장 안의 사각 영역이다. 아틀라스 파일(SpriteAtlas)이 만들며 경로는 "아틀라스경로|하위이름"이다. */
class Sprite : public Asset
{
public:
	Sprite(std::string newName, std::string newPath, std::shared_ptr<const Texture2D> newTexture, const Vector2& newUvPosition, const Vector2& newUvSize);

	/** Missing이면 nullptr다. */
	const std::shared_ptr<const Texture2D>& GetTexture() const { return texture; }

	/** 텍스처 안 영역의 왼쪽 위와 크기다. 0에서 1 사이 UV다. */
	const Vector2& GetUvPosition() const { return uvPosition; }
	const Vector2& GetUvSize() const { return uvSize; }

private:
	std::shared_ptr<const Texture2D> texture;
	Vector2 uvPosition;
	Vector2 uvSize;
};
