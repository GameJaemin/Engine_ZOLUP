#include "UI/ImageWidget.h"

#include "Texture/Sprite.h"

#include <utility>

void ImageWidget::SetSprite(std::shared_ptr<const Sprite> newSprite)
{
	sprite = std::move(newSprite);
	renderTarget.reset();
}

void ImageWidget::SetRenderTarget(std::shared_ptr<const TextureRenderTarget2D> newRenderTarget)
{
	renderTarget = std::move(newRenderTarget);
	sprite.reset();
}

void ImageWidget::SetColor(const Vector3& newColor)
{
	color = newColor;
}

void ImageWidget::SetAlpha(float newAlpha)
{
	alpha = newAlpha;
}

void ImageWidget::SetImageSize(const Vector2& newImageSize)
{
	imageSize = newImageSize;
}

Vector2 ImageWidget::ComputeDesiredSize(float) const
{
	return imageSize;
}

void ImageWidget::PaintSelf(WidgetDrawList& drawList) const
{
	const Geometry& geometry = GetCachedGeometry();

	WidgetDrawElement element;
	element.position = geometry.GetAbsolutePosition();
	element.size = geometry.GetAbsoluteSize();
	if (renderTarget != nullptr) { element.texture = renderTarget; }
	else if (sprite != nullptr)
	{
		// 파일을 찾지 못한 스프라이트는 텍스처가 없어 흰 사각형이 되므로, Missing 텍스처처럼 그리지 않는다.
		if (sprite->IsMissing()) { return; }
		element.texture = sprite->GetTexture();
		element.uvPosition = sprite->GetUvPosition();
		element.uvSize = sprite->GetUvSize();
	}
	element.color = color;
	element.alpha = alpha;
	drawList.push_back(std::move(element));
}
