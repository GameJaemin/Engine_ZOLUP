#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "UI/Widget.h"

#include <cstdint>
#include <memory>
#include <string>

class Font;

/** UTF-8 문자열을 한 폰트로 그리는 위젯이다. 줄은 '\n'에서만 바꾸고 줄마다 왼쪽에 붙인다. 자식을 갖지 않는다. */
class TextBlock final : public Widget
{
public:
	/** UTF-8 문자열이다. 잘못된 바이트는 대체 글자(U+FFFD)로 본다. */
	void SetText(std::string newText);
	const std::string& GetText() const { return text; }

	/** nullptr이면 그리지 않고 원하는 크기는 0이다. */
	void SetFont(std::shared_ptr<const Font> newFont);
	const std::shared_ptr<const Font>& GetFont() const { return font; }

	/** 기준 도화지 픽셀 단위 크기다. 기본은 24이며 실제로 뽑는 크기는 fontSize * 화면 배율을 반올림한 값이다. */
	void SetFontSize(float newFontSize);
	float GetFontSize() const { return fontSize; }
	void SetBold(bool value) { bold = value; }
	bool IsBold() const { return bold; }

	/** 글자 색이다. 선형 색 공간의 값이며 기본은 흰색이다. */
	void SetColor(const Vector3& newColor);
	const Vector3& GetColor() const { return color; }

	/** 0은 완전히 투명, 1은 불투명이다. 기본은 1이다. */
	void SetAlpha(float newAlpha);
	float GetAlpha() const { return alpha; }

protected:
	Vector2 ComputeDesiredSize(float layoutScale) const override;
	void PaintSelf(WidgetDrawList& drawList) const override;

private:
	/** fontSize와 화면 배율로 뽑을 픽셀 크기다. 0이면 그리지 않는다. */
	std::uint32_t GetPixelSize(float layoutScale) const;

	/**
	 * pixelSize 픽셀 기준으로 글자를 배치하고 전체 크기를 픽셀로 반환한다.
	 * drawList가 nullptr이 아니면 origin(절대 좌표의 왼쪽 위)에서 시작해 글리프마다 요소를 넣는다.
	 */
	Vector2 LayoutText(std::uint32_t pixelSize, WidgetDrawList* drawList, const Vector2& origin) const;

private:
	std::string text;
	std::shared_ptr<const Font> font;
	float fontSize = 24.0f;
	bool bold = false;
	Vector3 color = { 1.0f, 1.0f, 1.0f };
	float alpha = 1.0f;
};
