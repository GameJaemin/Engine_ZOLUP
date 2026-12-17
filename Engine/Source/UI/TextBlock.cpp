#include "UI/TextBlock.h"

#include "Font.h"
#include "UI/GlyphCache.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>

namespace
{
	constexpr char32_t ReplacementCharacter = 0xFFFD;

	/**
	 * text의 index 위치에서 UTF-8 글자 하나를 풀고 index를 다음 글자로 옮긴다.
	 * 잘못된 바이트는 대체 글자 하나로 바꾸고 한 바이트만 넘긴다.
	 */
	char32_t DecodeNextCodepoint(std::string_view text, std::size_t& index)
	{
		const unsigned char lead = static_cast<unsigned char>(text[index]);
		if (lead < 0x80)
		{
			++index;
			return lead;
		}

		// 첫 바이트의 앞 비트로 글자의 바이트 수를 안다. 110xxxxx는 2, 1110xxxx는 3, 11110xxx는 4바이트다.
		std::size_t length = 0;
		char32_t codepoint = 0;
		if ((lead & 0xE0) == 0xC0) { length = 2; codepoint = lead & 0x1F; }
		else if ((lead & 0xF0) == 0xE0) { length = 3; codepoint = lead & 0x0F; }
		else if ((lead & 0xF8) == 0xF0) { length = 4; codepoint = lead & 0x07; }
		else
		{
			++index;
			return ReplacementCharacter;
		}

		if (index + length > text.size())
		{
			++index;
			return ReplacementCharacter;
		}

		// 뒤따르는 바이트는 모두 10xxxxxx이고 6비트씩 이어 붙인다.
		for (std::size_t offset = 1; offset < length; ++offset)
		{
			const unsigned char next = static_cast<unsigned char>(text[index + offset]);
			if ((next & 0xC0) != 0x80)
			{
				++index;
				return ReplacementCharacter;
			}
			codepoint = (codepoint << 6) | (next & 0x3F);
		}

		// 필요보다 길게 쓴 표현, UTF-16 대리 영역, 유니코드 범위 밖은 잘못된 글자로 본다.
		constexpr char32_t minimumByLength[] = { 0, 0, 0x80, 0x800, 0x10000 };
		if (codepoint < minimumByLength[length] || codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF))
		{
			++index;
			return ReplacementCharacter;
		}

		index += length;
		return codepoint;
	}
}

void TextBlock::SetText(std::string newText)
{
	text = std::move(newText);
}

void TextBlock::SetFont(std::shared_ptr<const Font> newFont)
{
	font = std::move(newFont);
}

void TextBlock::SetFontSize(float newFontSize)
{
	fontSize = newFontSize;
}

void TextBlock::SetColor(const Vector3& newColor)
{
	color = newColor;
}

void TextBlock::SetAlpha(float newAlpha)
{
	alpha = newAlpha;
}

Vector2 TextBlock::ComputeDesiredSize(float layoutScale) const
{
	const std::uint32_t pixelSize = GetPixelSize(layoutScale);
	if (pixelSize == 0) { return {}; }

	// 화면 픽셀로 잰 크기를 위젯 기준 단위로 돌려준다.
	const Vector2 pixelExtent = LayoutText(pixelSize, nullptr, {});
	return { pixelExtent.x / layoutScale, pixelExtent.y / layoutScale };
}

void TextBlock::PaintSelf(WidgetDrawList& drawList) const
{
	const Geometry& geometry = GetCachedGeometry();
	const std::uint32_t pixelSize = GetPixelSize(geometry.GetAbsoluteScale());
	if (pixelSize == 0) { return; }

	LayoutText(pixelSize, &drawList, geometry.GetAbsolutePosition());
}

std::uint32_t TextBlock::GetPixelSize(float layoutScale) const
{
	if (font == nullptr || fontSize <= 0.0f || layoutScale <= 0.0f) { return 0; }

	// SDF 셰이더가 없어 최종 화면 픽셀 크기로 뽑아야 선명하다. 아주 작아도 1픽셀은 뽑는다.
	return static_cast<std::uint32_t>(std::max(1L, std::lround(fontSize * layoutScale)));
}

Vector2 TextBlock::LayoutText(std::uint32_t pixelSize, WidgetDrawList* drawList, const Vector2& origin) const
{
	GlyphCache& glyphCache = GlyphCache::Get();

	FontLineMetrics metrics;
	if (!glyphCache.GetLineMetrics(font, pixelSize, metrics)) { return {}; }

	float penX = 0.0f;
	float maxLineWidth = 0.0f;
	std::size_t lineIndex = 0;

	std::size_t index = 0;
	while (index < text.size())
	{
		const char32_t codepoint = DecodeNextCodepoint(text, index);
		if (codepoint == U'\n')
		{
			maxLineWidth = std::max(maxLineWidth, penX);
			penX = 0.0f;
			++lineIndex;
			continue;
		}
		// '\r', 탭 같은 제어 문자는 모양이 없어 건너뛴다. 폰트가 0번 글리프(빈 상자)로 그리는 것을 막는다.
		if (codepoint < 0x20) { continue; }

		const GlyphEntry* glyph = glyphCache.FindOrAddGlyph(font, pixelSize, codepoint, bold);
		if (glyph == nullptr) { continue; }

		// 공백처럼 그림이 없는 글리프는 거리만 더한다.
		if (drawList != nullptr && glyph->page != nullptr)
		{
			// 줄마다 기준선 시작점을 정수 픽셀로 맞춘다. 글리프 크기와 어긋남도 정수라 텍스처가 1대1로 찍혀 흐려지지 않는다.
			const float baselineX = std::round(origin.x);
			const float baselineY = std::round(origin.y + metrics.ascender + metrics.lineHeight * static_cast<float>(lineIndex));

			WidgetDrawElement element;
			element.position = {
				baselineX + std::round(penX) + static_cast<float>(glyph->bearingX),
				baselineY - static_cast<float>(glyph->bearingY) };
			element.size = { static_cast<float>(glyph->width), static_cast<float>(glyph->height) };
			element.uvPosition = glyph->uvPosition;
			element.uvSize = glyph->uvSize;
			element.texture = glyph->page;
			element.color = color;
			element.alpha = alpha;
			drawList->push_back(std::move(element));
		}

		penX += glyph->advance;
	}

	maxLineWidth = std::max(maxLineWidth, penX);
	// 빈 문자열도 한 줄 높이를 차지해, 글자를 넣었다 지워도 배치가 흔들리지 않는다.
	const float height = metrics.lineHeight * static_cast<float>(lineIndex + 1);
	return { maxLineWidth, height };
}
