#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"

#include <memory>
#include <vector>

class Texture2D;

/** 화면에 그릴 사각형 하나다. */
struct WidgetDrawElement
{
	// 절대 좌표의 왼쪽 위다. 단위는 뷰포트 출력 대상의 픽셀이다.
	Vector2 position;

	// 픽셀 크기다.
	Vector2 size;

	// nullptr이면 color만으로 채운다.
	std::shared_ptr<const Texture2D> texture;

	// 텍스처에 곱하는 색이다. 선형 색 공간의 값이다.
	Vector3 color = { 1.0f, 1.0f, 1.0f };

	// 0은 완전히 투명, 1은 불투명이다.
	float alpha = 1.0f;
};

/** 한 프레임에 그릴 요소의 목록이다. 앞쪽 요소가 아래, 뒤쪽 요소가 위에 그려진다. */
using WidgetDrawList = std::vector<WidgetDrawElement>;
