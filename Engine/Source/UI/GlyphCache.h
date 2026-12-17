#pragma once

#include "Core/Math/Vector2.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

class Font;
struct FT_FaceRec_;
struct FT_LibraryRec_;

/**
 * 글리프 그림을 모아 둔 RGBA8 텍스처 한 장의 CPU 픽셀이다. RGB는 흰색이고 알파에 글리프 모양이 있다.
 * GlyphCache가 소유하며 주소는 GlyphCache가 살아 있는 동안 바뀌지 않는다.
 */
class FontAtlasPage
{
public:
	FontAtlasPage(std::uint32_t newIndex, std::uint32_t newWidth, std::uint32_t newHeight);

	/** GlyphCache 안에서 몇 번째 장인지다. 렌더러에 올릴 텍스처 이름을 만들 때 쓴다. */
	std::uint32_t GetIndex() const { return index; }
	std::uint32_t GetWidth() const { return width; }
	std::uint32_t GetHeight() const { return height; }
	/** 왼쪽 위부터 행 순서, 한 픽셀 4바이트(R, G, B, A)다. */
	std::span<const std::byte> GetPixels() const { return pixels; }
	/** 글리프를 그려 넣을 때마다 늘어난다. 올린 뒤 값이 바뀌었으면 다시 올린다. */
	std::uint64_t GetRevision() const { return revision; }

	/** 픽셀 크기 allocWidth x allocHeight의 자리를 잡는다. 이 장에 자리가 없으면 false다. */
	bool TryAllocate(std::uint32_t allocWidth, std::uint32_t allocHeight, std::uint32_t& outX, std::uint32_t& outY);

	/** 잡은 자리에 8비트 흑백 그림을 알파로 복사한다. sourcePitch는 한 행의 바이트 수다. */
	void WriteAlpha(std::uint32_t x, std::uint32_t y, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
		const unsigned char* source, std::uint32_t sourcePitch);

private:
	std::uint32_t index = 0;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	// 한 줄씩 왼쪽부터 채운다. 다음 글리프를 놓을 왼쪽 위와 지금 줄에서 가장 큰 높이다.
	std::uint32_t cursorX = 0;
	std::uint32_t cursorY = 0;
	std::uint32_t rowHeight = 0;
	std::vector<std::byte> pixels;
	std::uint64_t revision = 0;
};

/** 폰트 한 줄의 세로 치수다. 단위는 픽셀이고 기준선에서 위가 양수다. */
struct FontLineMetrics
{
	// 기준선에서 글자 윗선까지
	float ascender = 0.0f;
	// 기준선에서 글자 아랫선까지, 보통 음수
	float descender = 0.0f;
	// 한 줄의 기준선에서 다음 줄 기준선까지
	float lineHeight = 0.0f;
};

/** 아틀라스에 들어간 글리프 하나의 정보다. 픽셀 값은 정수 픽셀에 맞춰져 있다. */
struct GlyphEntry
{
	// 이 글리프의 기준점에서 다음 글리프 기준점까지의 가로 거리, 픽셀.
	float advance = 0.0f;
	// 기준점에서 그림 왼쪽 위까지의 거리, 픽셀. x는 오른쪽, y는 위쪽이 양수다.
	int bearingX = 0;
	int bearingY = 0;
	// 그림 크기, 픽셀. 공백처럼 그림이 없으면 0이고 page는 nullptr이다.
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	// 비소유. GlyphCache가 살아 있는 동안 유효하다.
	const FontAtlasPage* page = nullptr;
	// 아틀라스 안의 위치와 크기, 0에서 1 사이 UV.
	Vector2 uvPosition;
	Vector2 uvSize;
};

/**
 * FreeType으로 글리프를 그려 아틀라스 장에 모으고 (폰트, 픽셀 크기, 글리프 번호, 굵기)별로 재사용한다.
 * Engine이 값으로 소유하며 Get으로 빌려 쓴다. 한 번에 하나만 존재하고 메인 스레드에서 사용한다.
 * 아틀라스 장은 지우지 않으며, 연 폰트는 GlyphCache가 사라질 때까지 붙잡는다.
 */
class GlyphCache
{
	// 생성과 소멸
public:
	/** FreeType을 초기화하고 Get의 대상으로 등록한다. 초기화에 실패하면 로그를 남기고 모든 조회가 실패한다. */
	GlyphCache();
	~GlyphCache();

	GlyphCache(const GlyphCache&) = delete;
	GlyphCache& operator=(const GlyphCache&) = delete;
	GlyphCache(GlyphCache&&) = delete;
	GlyphCache& operator=(GlyphCache&&) = delete;

	/** 등록된 캐시를 빌려준다. 엔진 생성부터 소멸까지만 호출한다. */
	static GlyphCache& Get();

	// 조회
public:
	/** font의 pixelSize 픽셀 기준 줄 치수를 채운다. 폰트를 열지 못하거나 pixelSize가 0이면 false다. */
	bool GetLineMetrics(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize, FontLineMetrics& outMetrics);

	/**
	 * codepoint 글자의 글리프를 찾고, 없으면 그려서 아틀라스에 넣는다. 폰트에 없는 글자는 폰트의 0번 글리프로 대신한다.
	 * 실패하면 로그를 남기고 nullptr이다. 반환 주소는 GlyphCache가 살아 있는 동안 유효하다.
	 */
	const GlyphEntry* FindOrAddGlyph(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize, char32_t codepoint, bool bold = false);

private:
	struct FaceEntry
	{
		// FreeType이 바이트를 복사하지 않고 읽으므로 face를 닫을 때까지 폰트를 붙잡는다.
		std::shared_ptr<const Font> font;
		// nullptr이면 열기에 실패한 폰트다. 같은 실패 로그를 반복하지 않으려고 남겨 둔다.
		FT_FaceRec_* face = nullptr;
		// 마지막으로 지정한 픽셀 크기다. 0이면 아직 지정하지 않았다.
		std::uint32_t currentPixelSize = 0;
	};

	struct GlyphKey
	{
		const Font* font = nullptr;
		std::uint32_t pixelSize = 0;
		std::uint32_t glyphIndex = 0;
		bool bold = false;

		auto operator<=>(const GlyphKey&) const = default;
	};

	/** 폰트를 처음 보면 열고, pixelSize로 맞춘 face를 반환한다. 실패하면 nullptr이다. */
	FaceEntry* PrepareFace(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize);

	/** 그림을 마지막 장에 넣고, 자리가 없으면 새 장을 만든다. entry의 page와 UV를 채운다. */
	bool AddToAtlas(std::uint32_t bitmapWidth, std::uint32_t bitmapHeight, const unsigned char* buffer,
		std::uint32_t pitch, GlyphEntry& entry);

private:
	// 비소유. 생성자에서 등록하고 소멸자에서 비운다.
	static GlyphCache* instance;

	// nullptr이면 FreeType 초기화에 실패했다.
	FT_LibraryRec_* library = nullptr;
	std::map<const Font*, FaceEntry> faces;
	// map 원소는 주소가 바뀌지 않으므로 GlyphEntry 포인터를 돌려줄 수 있다.
	std::map<GlyphKey, GlyphEntry> glyphs;
	// 장 주소를 위젯 그리기 요소가 가리키므로 unique_ptr로 둔다.
	std::vector<std::unique_ptr<FontAtlasPage>> pages;
};
