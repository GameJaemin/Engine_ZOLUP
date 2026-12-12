#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "UI/Widget.h"

#include <memory>

class Texture2D;
class TextureRenderTarget2D;

/** 텍스처 하나, 렌더 타깃 하나 또는 단색 사각형을 그리는 위젯이다. 자식을 갖지 않는다. */
class ImageWidget final : public Widget
{
public:
	/** nullptr이면 색만으로 채운다. 지정한 렌더 타깃은 해제한다. */
	void SetTexture(std::shared_ptr<const Texture2D> newTexture);
	const std::shared_ptr<const Texture2D>& GetTexture() const { return texture; }

	/**
	 * 렌더 타깃의 최신 결과를 그린다. 지정한 텍스처는 해제하며, nullptr이면 색만으로 채운다.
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

	/** 이 위젯의 원하는 크기다. 위젯 기준 단위이며 기본은 32x32다. 텍스처를 바꿔도 따라 바뀌지 않는다. */
	void SetImageSize(const Vector2& newImageSize);
	const Vector2& GetImageSize() const { return imageSize; }

protected:
	Vector2 ComputeDesiredSize(float layoutScale) const override;
	void PaintSelf(WidgetDrawList& drawList) const override;

private:
	std::shared_ptr<const Texture2D> texture;
	// texture와 동시에 지정되지 않는다.
	std::shared_ptr<const TextureRenderTarget2D> renderTarget;
	Vector3 color = { 1.0f, 1.0f, 1.0f };
	float alpha = 1.0f;
	Vector2 imageSize = { 32.0f, 32.0f };
};
