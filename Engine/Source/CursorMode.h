#pragma once

/** 커서를 보일지, 붙잡아 둘지를 함께 정하는 상태다. */
enum class CursorMode
{
	// 보통 커서다. 숨기거나 붙잡지 않는다.
	Visible,
	// 숨기고 들어간 순간의 위치에 붙잡는다. 이동량은 Raw Input으로만 받고, Visible로 돌아오면 그 자리에 다시 보인다.
	Captured,
};
