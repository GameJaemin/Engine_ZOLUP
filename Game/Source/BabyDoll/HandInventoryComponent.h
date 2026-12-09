#pragma once
#include "Component/Component.h"
#include <array>

/**
 * 손에 든 아이템 ID와 카드키 전용 칸(v5 4.7)을 관리한다. 카드키는 손과 따로 1개를 두고,
 * 주우면 바로 이 칸으로 가며 문에 한 번 쓰면 사라진다. 숨기 중 아이템 처리 등 보류된 규칙은 추가하지 않는다.
 */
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
	bool Contains(int item) const { return item > 0 && (held == item || card == item); }
	// 손에 든 것만 (카드키 칸 제외).
	bool Holds(int item) const { return item > 0 && held == item; }
	void Consume() { held = 0; }
	bool TakeCard(int item)
	{
		if (item <= 0 || card != 0) { return false; }
		card = item;
		return true;
	}
	int GetCard() const { return card; }
	void ConsumeCard() { card = 0; }
	// 저장 형식 {카드키 칸, 손}. 예전 저장의 첫 칸은 늘 0이었다.
	std::array<int, 2> Capture() const { return {card, held}; }
	void Restore(const std::array<int, 2>& state) { card = state[0]; held = state[1]; }
private:
	int held = 0;
	int card = 0;
};
