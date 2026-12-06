#pragma once

#include <array>

class World;

/** 프레임 시간과 World의 객체 수를 보여 주는 창이다. */
class StatsPanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * isOpen이 false면 아무것도 하지 않는다. 창의 X 버튼을 누르면 isOpen을 false로 바꾼다.
	 * 프레임 시간은 isOpen인 동안에만 쌓이므로 창을 다시 열면 그래프에 닫기 전 값이 남아 있다.
	 */
	void Draw(const World& world, bool& isOpen);

public:
	// ImGui 창 이름이다. "창" 메뉴 항목도 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Stats";

private:
	static constexpr int FrameHistoryCount = 120;

	// 최근 프레임 시간(ms)이다. 원형으로 쓰며 nextFrameIndex가 가장 오래된 값의 자리다.
	std::array<float, FrameHistoryCount> frameTimesMs{};
	// 다음에 쓸 자리다. 0 이상 FrameHistoryCount 미만이다.
	int nextFrameIndex = 0;
};
