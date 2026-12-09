#pragma once

/** 슬롯 안에서 자식을 가로로 놓는 방법이다. Fill은 남은 폭을 모두 쓰고, 나머지는 원하는 크기로 그 쪽에 붙인다. */
enum class HorizontalAlignment
{
	Fill,
	Left,
	Center,
	Right,
};

/** 슬롯 안에서 자식을 세로로 놓는 방법이다. Fill은 남은 높이를 모두 쓰고, 나머지는 원하는 크기로 그 쪽에 붙인다. */
enum class VerticalAlignment
{
	Fill,
	Top,
	Center,
	Bottom,
};
