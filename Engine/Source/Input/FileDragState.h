#pragma once

#include "Input/InputState.h"

#include <filesystem>
#include <vector>

/** 탐색기에서 창 위로 끌고 있는 파일의 상태다. 메인 스레드에서만 읽고 쓴다. */
struct FileDragState
{
	// 파일을 끌고 창 위에 있는 동안 true다. 놓이거나 창을 벗어나면 false다.
	bool isDragging = false;
	// 받는 위치에 놓인 프레임에만 true다. 다음 프레임 시작 때 paths와 함께 비운다.
	bool wasDropped = false;
	// 클라이언트 좌표의 커서 위치다. isDragging 또는 wasDropped일 때만 유효하다.
	MouseCoordinates position;
	// 끌고 있거나 놓인 파일과 폴더의 절대 경로다.
	std::vector<std::filesystem::path> paths;
};
