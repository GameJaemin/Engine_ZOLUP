#include "Texture/Sprite.h"

#include <utility>

Sprite::Sprite(std::string newName, std::string newPath, std::shared_ptr<const Texture2D> newTexture, const Vector2& newUvPosition, const Vector2& newUvSize)
	: Asset(std::move(newName), std::move(newPath)), texture(std::move(newTexture)), uvPosition(newUvPosition), uvSize(newUvSize)
{
}
