#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"

#include <memory>
#include <variant>
#include <vector>

class FontAtlasPage;
class Texture2D;
class TextureRenderTarget2D;

/**
 * 요소가 쓰는 텍스처다. 빈 shared_ptr 또는 nullptr이면 텍스처 없이 color만으로 채운다.
 * FontAtlasPage는 비소유이며 GlyphCache가 장을 지우지 않으므로 엔진이 끝날 때까지 유효하다.
 * TextureRenderTarget2D는 이 목록이 위젯 제출이 끝날 때까지 살려 둔다. 아직 텍스처가 없거나 해제되었으면 그 요소는 그리지 않는다.
 */
using WidgetTextureSource = std::variant<std::shared_ptr<const Texture2D>, const FontAtlasPage*, std::shared_ptr<const TextureRenderTarget2D>>;

/** 화면에 그릴 사각형 하나다. */
struct WidgetDrawElement
{
	// 절대 좌표의 왼쪽 위다. 단위는 뷰포트 출력 대상의 픽셀이다.
	Vector2 position;

	// 픽셀 크기다.
	Vector2 size;

	// 텍스처 안에서 쓸 영역의 왼쪽 위와 크기다. 0에서 1 사이 UV이며 기본은 텍스처 전체다.
	Vector2 uvPosition = { 0.0f, 0.0f };
	Vector2 uvSize = { 1.0f, 1.0f };

	WidgetTextureSource texture;

	// 텍스처에 곱하는 색이다. 선형 색 공간의 값이다.
	Vector3 color = { 1.0f, 1.0f, 1.0f };

	// 0은 완전히 투명, 1은 불투명이다.
	float alpha = 1.0f;
};

/** 한 프레임에 그릴 요소의 목록이다. 앞쪽 요소가 아래, 뒤쪽 요소가 위에 그려진다. */
using WidgetDrawList = std::vector<WidgetDrawElement>;
