#pragma once

/** 창이 화면을 차지하는 방식이다. */
enum class WindowMode
{
	// 테두리와 제목 표시줄이 있는 보통 창이다.
	Windowed,
	// 테두리 없이 창이 있는 모니터 전체를 덮는다. 화면 해상도는 바꾸지 않는다.
	WindowedFullscreen,
	// 화면 해상도를 바꿔 모니터 전체를 쓴다. 아직 지원하지 않으며 요청하면 실패한다.
	Fullscreen,
};
