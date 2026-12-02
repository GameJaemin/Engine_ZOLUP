#pragma once
#include "Component/Component.h"
#include <array>

/** 손에 든 아이템 ID만 관리한다. 숨기 중 아이템 처리 등 보류된 규칙은 추가하지 않는다. */
class HandInventoryComponent final : public Component
{
public:
	bool Take(int item, int hand)
	{
		if (item <= 0 || hand < 0 || hand > 1 || held != 0) { return false; }
		held = item;
		return true;
	}
	bool CanUse(int item, int hand) const { return Get(hand) == item && item > 0; }
	int Get(int hand) const { return hand == 1 ? held : 0; }
	bool Contains(int item) const { return item > 0 && held == item; }
	void Consume() { held = 0; }
	// 기존 저장 형식을 유지한다. 예전 양손 저장은 오른손, 왼손 순서로 한 개만 복원한다.
	std::array<int, 2> Capture() const { return {0, held}; }
	void Restore(const std::array<int, 2>& state) { held = state[1] > 0 ? state[1] : state[0]; }
private:
	int held = 0;
};
