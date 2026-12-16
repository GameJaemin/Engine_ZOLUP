#include "UI/ImageWidget.h"

#include "Texture/Sprite.h"
#include "Texture/Texture2D.h"

#include <algorithm>
#include <utility>

namespace
{
	/** 한 축을 시작 테두리, 가운데, 끝 테두리의 세 칸으로 나눈 결과다. 위치와 크기는 절대 좌표 픽셀, UV는 텍스처 전체 기준이다. */
	struct SliceAxis
	{
		float position[3];
		float size[3];
		float uvPosition[3];
		float uvSize[3];
	};

	/**
	 * 한 축을 세 칸으로 나눈다. 테두리는 텍스처 픽셀이며 화면에서는 scale을 곱한다.
	 * 두 테두리 합이 그릴 크기나 스프라이트 영역보다 크면 두 테두리를 같은 비율로 줄인다.
	 */
	SliceAxis SplitAxis(float position, float size, float uvPosition, float uvSize, float texturePixels, float scale, float startMargin, float endMargin)
	{
		float startSize = startMargin * scale;
		float endSize = endMargin * scale;
		const float sizeSum = startSize + endSize;
		if (sizeSum > size)
		{
			const float shrink = size / sizeSum;
			startSize *= shrink;
			endSize *= shrink;
		}

		float startUv = startMargin / texturePixels;
		float endUv = endMargin / texturePixels;
		const float uvSum = startUv + endUv;
		if (uvSum > uvSize)
		{
			const float shrink = uvSize / uvSum;
			startUv *= shrink;
			endUv *= shrink;
		}

		SliceAxis axis;
		axis.position[0] = position;
		axis.position[1] = position + startSize;
		axis.position[2] = position + size - endSize;
		axis.size[0] = startSize;
		axis.size[1] = size - startSize - endSize;
		axis.size[2] = endSize;
		axis.uvPosition[0] = uvPosition;
		axis.uvPosition[1] = uvPosition + startUv;
		axis.uvPosition[2] = uvPosition + uvSize - endUv;
		axis.uvSize[0] = startUv;
		axis.uvSize[1] = uvSize - startUv - endUv;
		axis.uvSize[2] = endUv;
		return axis;
	}
}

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

void ImageWidget::SetSliceMargin(const Margin& newSliceMargin)
{
	// 음수 두께는 뜻이 없어 0으로 둔다.
	sliceMargin.left = std::max(newSliceMargin.left, 0.0f);
	sliceMargin.top = std::max(newSliceMargin.top, 0.0f);
	sliceMargin.right = std::max(newSliceMargin.right, 0.0f);
	sliceMargin.bottom = std::max(newSliceMargin.bottom, 0.0f);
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

	const bool sliced = sprite != nullptr && renderTarget == nullptr
		&& (sliceMargin.left > 0.0f || sliceMargin.top > 0.0f || sliceMargin.right > 0.0f || sliceMargin.bottom > 0.0f);
	if (!sliced)
	{
		drawList.push_back(std::move(element));
		return;
	}

	// 배치가 음수나 0 크기를 줄 수 있다. 그릴 것이 없고, 나누면 0으로 나누게 된다.
	if (element.size.x <= 0.0f || element.size.y <= 0.0f) { return; }

	const Texture2D& texture = *sprite->GetTexture();
	const float scale = geometry.GetAbsoluteScale();
	const SliceAxis columns = SplitAxis(element.position.x, element.size.x, element.uvPosition.x, element.uvSize.x,
		static_cast<float>(texture.GetWidth()), scale, sliceMargin.left, sliceMargin.right);
	const SliceAxis rows = SplitAxis(element.position.y, element.size.y, element.uvPosition.y, element.uvSize.y,
		static_cast<float>(texture.GetHeight()), scale, sliceMargin.top, sliceMargin.bottom);

	// 9칸 모두 같은 텍스처라 WidgetRenderer가 한 묶음으로 그린다.
	for (int row = 0; row < 3; ++row)
	{
		for (int column = 0; column < 3; ++column)
		{
			if (columns.size[column] <= 0.0f || rows.size[row] <= 0.0f) { continue; }

			WidgetDrawElement cell = element;
			cell.position = { columns.position[column], rows.position[row] };
			cell.size = { columns.size[column], rows.size[row] };
			cell.uvPosition = { columns.uvPosition[column], rows.uvPosition[row] };
			cell.uvSize = { columns.uvSize[column], rows.uvSize[row] };
			drawList.push_back(std::move(cell));
		}
	}
}
