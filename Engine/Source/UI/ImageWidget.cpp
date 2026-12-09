#include "UI/ImageWidget.h"

#include <utility>

void ImageWidget::SetTexture(std::shared_ptr<const Texture2D> newTexture)
{
	texture = std::move(newTexture);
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
	element.texture = texture;
	element.color = color;
	element.alpha = alpha;
	drawList.push_back(std::move(element));
}
