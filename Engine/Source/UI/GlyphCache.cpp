#include "UI/GlyphCache.h"

#include "Core/Log.h"
#include "Font.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_SYNTHESIS_H

#include <algorithm>
#include <cassert>
#include <format>
#include <string>
#include <utility>

namespace
{
	// 장 한 변의 픽셀 수다. 32픽셀 한글이 장 하나에 대략 800자 들어간다.
	constexpr std::uint32_t AtlasPageSize = 1024;
	// 글리프 사이와 가장자리의 빈 픽셀 수다. 선형 샘플링이 옆 글리프를 섞지 않게 한다.
	constexpr std::uint32_t GlyphSpacing = 1;

	std::string MakeErrorText(FT_Error error)
	{
		const char* text = FT_Error_String(error);
		return text != nullptr ? std::string(text) : std::format("error {}", error);
	}
}

FontAtlasPage::FontAtlasPage(std::uint32_t newIndex, std::uint32_t newWidth, std::uint32_t newHeight)
	: index(newIndex), width(newWidth), height(newHeight), cursorX(GlyphSpacing), cursorY(GlyphSpacing)
{
	// 빈 곳도 RGB를 흰색으로 둔다. 가장자리에서 섞여도 글자 색이 어두워지지 않는다.
	pixels.resize(static_cast<std::size_t>(width) * height * 4);
	for (std::size_t offset = 0; offset < pixels.size(); offset += 4)
	{
		pixels[offset + 0] = std::byte{ 255 };
		pixels[offset + 1] = std::byte{ 255 };
		pixels[offset + 2] = std::byte{ 255 };
		pixels[offset + 3] = std::byte{ 0 };
	}
}

bool FontAtlasPage::TryAllocate(std::uint32_t allocWidth, std::uint32_t allocHeight, std::uint32_t& outX, std::uint32_t& outY)
{
	// 지금 줄에 가로 자리가 없으면 다음 줄로 내려간다.
	std::uint32_t paddedRight = cursorX + allocWidth + GlyphSpacing;
	if (paddedRight > width)
	{
		cursorX = GlyphSpacing;
		cursorY += rowHeight + GlyphSpacing;
		rowHeight = 0;
		paddedRight = cursorX + allocWidth + GlyphSpacing;
	}

	const std::uint32_t paddedBottom = cursorY + allocHeight + GlyphSpacing;
	if (paddedRight > width || paddedBottom > height) { return false; }

	outX = cursorX;
	outY = cursorY;
	cursorX += allocWidth + GlyphSpacing;
	rowHeight = std::max(rowHeight, allocHeight);
	return true;
}

void FontAtlasPage::WriteAlpha(std::uint32_t x, std::uint32_t y, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
	const unsigned char* source, std::uint32_t sourcePitch)
{
	for (std::uint32_t row = 0; row < sourceHeight; ++row)
	{
		const unsigned char* sourceRow = source + static_cast<std::size_t>(row) * sourcePitch;
		std::byte* destinationRow = pixels.data() + (static_cast<std::size_t>(y + row) * width + x) * 4;
		for (std::uint32_t column = 0; column < sourceWidth; ++column)
		{
			destinationRow[column * 4 + 3] = static_cast<std::byte>(sourceRow[column]);
		}
	}
	++revision;
}

GlyphCache* GlyphCache::instance = nullptr;

GlyphCache::GlyphCache()
{
	assert(instance == nullptr && "GlyphCache는 한 번에 하나만 존재해야 한다.");
	instance = this;

	FT_Library newLibrary = nullptr;
	const FT_Error error = FT_Init_FreeType(&newLibrary);
	if (error != 0)
	{
		Log::Write(LogLevel::Error, "GlyphCache", "Failed to initialize FreeType: " + MakeErrorText(error));
		return;
	}
	library = newLibrary;
}

GlyphCache::~GlyphCache()
{
	// face를 먼저 닫고 라이브러리를 닫는다. 폰트 바이트는 face를 닫은 뒤 faces와 함께 풀린다.
	for (auto& [font, entry] : faces)
	{
		if (entry.face != nullptr) { FT_Done_Face(entry.face); }
	}
	if (library != nullptr) { FT_Done_FreeType(library); }
	if (instance == this) { instance = nullptr; }
}

GlyphCache& GlyphCache::Get()
{
	assert(instance != nullptr && "GlyphCache가 없을 때 Get을 호출했다.");
	return *instance;
}

bool GlyphCache::GetLineMetrics(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize, FontLineMetrics& outMetrics)
{
	const FaceEntry* entry = PrepareFace(font, pixelSize);
	if (entry == nullptr) { return false; }

	// FreeType 크기 값은 1/64 픽셀 단위다.
	const FT_Size_Metrics& metrics = entry->face->size->metrics;
	outMetrics.ascender = metrics.ascender / 64.0f;
	outMetrics.descender = metrics.descender / 64.0f;
	outMetrics.lineHeight = metrics.height / 64.0f;
	return true;
}

const GlyphEntry* GlyphCache::FindOrAddGlyph(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize, char32_t codepoint, bool bold)
{
	const FaceEntry* faceEntry = PrepareFace(font, pixelSize);
	if (faceEntry == nullptr) { return nullptr; }

	FT_Face face = faceEntry->face;
	// 폰트에 없는 글자는 0을 받는다. 0번은 폰트가 정한 대체 글리프(보통 빈 상자)다.
	const FT_UInt glyphIndex = FT_Get_Char_Index(face, codepoint);
	const GlyphKey key{ font.get(), pixelSize, glyphIndex, bold };
	if (const auto found = glyphs.find(key); found != glyphs.end()) { return &found->second; }

	// FT_LOAD_RENDER는 그림을 8비트 흑백으로 그려 face->glyph->bitmap에 둔다.
	const FT_Error error = FT_Load_Glyph(face, glyphIndex, FT_LOAD_RENDER);
	if (error != 0)
	{
		Log::Write(LogLevel::Error, "GlyphCache", std::format("Failed to render glyph U+{:04X}: {}",
			static_cast<std::uint32_t>(codepoint), MakeErrorText(error)));
		return nullptr;
	}

	const FT_GlyphSlot slot = face->glyph;
	if (bold && slot->bitmap.width > 0 && slot->bitmap.rows > 0)
	{
		FT_GlyphSlot_Embolden(slot);
	}
	const FT_Bitmap& bitmap = slot->bitmap;
	GlyphEntry entry;
	entry.advance = slot->advance.x / 64.0f;
	entry.bearingX = slot->bitmap_left;
	entry.bearingY = slot->bitmap_top;
	entry.width = bitmap.width;
	entry.height = bitmap.rows;

	if (bitmap.width > 0 && bitmap.rows > 0)
	{
		// 흑백 8비트이고 위에서 아래로 놓인 그림만 받는다. FT_LOAD_RENDER의 기본 결과가 이 형식이다.
		if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || bitmap.pitch < 0)
		{
			Log::Write(LogLevel::Error, "GlyphCache", std::format("Unsupported glyph bitmap U+{:04X}",
				static_cast<std::uint32_t>(codepoint)));
			return nullptr;
		}
		if (!AddToAtlas(bitmap.width, bitmap.rows, bitmap.buffer, static_cast<std::uint32_t>(bitmap.pitch), entry))
		{
			return nullptr;
		}
	}

	return &glyphs.emplace(key, entry).first->second;
}

GlyphCache::FaceEntry* GlyphCache::PrepareFace(const std::shared_ptr<const Font>& font, std::uint32_t pixelSize)
{
	// Missing 폰트는 바이트가 비어 FreeType이 열지 못한다. 없는 파일이라는 경고는 Missing을 만들 때 이미 남았다.
	if (library == nullptr || !IsAssetUsable(font.get()) || pixelSize == 0) { return nullptr; }

	auto found = faces.find(font.get());
	if (found == faces.end())
	{
		FaceEntry newEntry;
		newEntry.font = font;
		const std::span<const std::byte> bytes = font->GetBytes();
		FT_Face newFace = nullptr;
		const FT_Error error = FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte*>(bytes.data()),
			static_cast<FT_Long>(bytes.size()), 0, &newFace);
		if (error != 0)
		{
			Log::Write(LogLevel::Error, "GlyphCache", "Failed to open font " + font->GetPath() + ": " + MakeErrorText(error));
		}
		else
		{
			newEntry.face = newFace;
		}
		found = faces.emplace(font.get(), std::move(newEntry)).first;
	}

	FaceEntry& entry = found->second;
	if (entry.face == nullptr) { return nullptr; }

	if (entry.currentPixelSize != pixelSize)
	{
		const FT_Error error = FT_Set_Pixel_Sizes(entry.face, 0, pixelSize);
		if (error != 0)
		{
			Log::Write(LogLevel::Error, "GlyphCache", std::format("Failed to set pixel size {}: {}", pixelSize, MakeErrorText(error)));
			return nullptr;
		}
		entry.currentPixelSize = pixelSize;
	}
	return &entry;
}

bool GlyphCache::AddToAtlas(std::uint32_t bitmapWidth, std::uint32_t bitmapHeight, const unsigned char* buffer,
	std::uint32_t pitch, GlyphEntry& entry)
{
	const std::uint32_t paddedWidth = bitmapWidth + GlyphSpacing * 2;
	const std::uint32_t paddedHeight = bitmapHeight + GlyphSpacing * 2;
	if (paddedWidth > AtlasPageSize || paddedHeight > AtlasPageSize)
	{
		Log::Write(LogLevel::Error, "GlyphCache", std::format("Glyph {}x{} is larger than atlas page", bitmapWidth, bitmapHeight));
		return false;
	}

	// 앞 장들은 이미 찼으므로 마지막 장에만 넣어 본다.
	std::uint32_t x = 0;
	std::uint32_t y = 0;
	if (pages.empty() || !pages.back()->TryAllocate(bitmapWidth, bitmapHeight, x, y))
	{
		const std::uint32_t newIndex = static_cast<std::uint32_t>(pages.size());
		pages.push_back(std::make_unique<FontAtlasPage>(newIndex, AtlasPageSize, AtlasPageSize));
		if (!pages.back()->TryAllocate(bitmapWidth, bitmapHeight, x, y)) { return false; }
	}

	FontAtlasPage& page = *pages.back();
	page.WriteAlpha(x, y, bitmapWidth, bitmapHeight, buffer, pitch);

	const float pageWidth = static_cast<float>(page.GetWidth());
	const float pageHeight = static_cast<float>(page.GetHeight());
	entry.page = &page;
	entry.uvPosition = { x / pageWidth, y / pageHeight };
	entry.uvSize = { bitmapWidth / pageWidth, bitmapHeight / pageHeight };
	return true;
}
