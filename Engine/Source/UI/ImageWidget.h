#pragma once

#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "UI/Widget.h"

#include <memory>

class Sprite;
class TextureRenderTarget2D;

/** 스프라이트 하나, 렌더 타깃 하나 또는 단색 사각형을 그리는 위젯이다. 자식을 갖지 않는다. */
class ImageWidget final : public Widget
{
public:
	/** nullptr이면 색만으로 채운다. 지정한 렌더 타깃은 해제한다. 파일을 찾지 못한(Missing) 스프라이트면 그리지 않는다. */
	void SetSprite(std::shared_ptr<const Sprite> newSprite);
	const std::shared_ptr<const Sprite>& GetSprite() const { return sprite; }

	/**
	 * 렌더 타깃의 최신 결과를 그린다. 지정한 스프라이트는 해제하며, nullptr이면 색만으로 채운다.
	 * 타깃의 텍스처가 아직 없거나 소유자가 사라져 해제되었으면 그리지 않는다.
	 */
	void SetRenderTarget(std::shared_ptr<const TextureRenderTarget2D> newRenderTarget);
	const std::shared_ptr<const TextureRenderTarget2D>& GetRenderTarget() const { return renderTarget; }

	/** 텍스처에 곱하는 색이다. 선형 색 공간의 값이며 기본은 흰색이다. */
	void SetColor(const Vector3& newColor);
	const Vector3& GetColor() const { return color; }

	/** 0은 완전히 투명, 1은 불투명이다. 기본은 1이다. */
	void SetAlpha(float newAlpha);
	float GetAlpha() const { return alpha; }

	/** 이 위젯의 원하는 크기다. 위젯 기준 단위이며 기본은 32x32다. 스프라이트를 바꿔도 따라 바뀌지 않는다. */
	void SetImageSize(const Vector2& newImageSize);
	const Vector2& GetImageSize() const { return imageSize; }

	/**
	 * 스프라이트 테두리 두께(left, top, right, bottom)다. 단위는 스프라이트 텍스처 픽셀이며 화면에는 같은 수의 위젯 단위로 그린다.
	 * 모두 0이면 통째로 늘리고, 아니면 모서리는 그대로 두고 변과 가운데만 늘린다. 렌더 타깃에는 쓰지 않는다.
	 */
	void SetSliceMargin(const Margin& newSliceMargin);
	const Margin& GetSliceMargin() const { return sliceMargin; }

protected:
	Vector2 ComputeDesiredSize(float layoutScale) const override;
	void PaintSelf(WidgetDrawList& drawList) const override;

private:
	std::shared_ptr<const Sprite> sprite;
	// sprite와 동시에 지정되지 않는다.
	std::shared_ptr<const TextureRenderTarget2D> renderTarget;
	Vector3 color = { 1.0f, 1.0f, 1.0f };
	float alpha = 1.0f;
	Vector2 imageSize = { 32.0f, 32.0f };
	Margin sliceMargin;
};
