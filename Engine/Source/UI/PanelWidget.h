#pragma once

#include "UI/PanelSlot.h"
#include "UI/Widget.h"

#include <cstddef>
#include <memory>
#include <vector>

/** 자식을 슬롯으로 담는 위젯이다. 자식을 배치하는 방식과 슬롯 타입은 파생 패널이 정한다. */
class PanelWidget : public Widget
{
	// 자식
public:
	/**
	 * 자식을 맨 뒤에 붙이고 만든 슬롯을 빌려준다. 빈 입력이거나 더 받을 수 없으면 nullptr를 반환하고 입력 위젯은 정리한다.
	 * newChild는 이 패널 자신이나 조상이면 안 된다.
	 */
	PanelSlot* AddChild(std::unique_ptr<Widget> newChild);

	/** child를 떼어 소유권을 돌려준다. 이 패널의 직계 자식이 아니면 nullptr이다. */
	std::unique_ptr<Widget> RemoveChild(Widget& child);

	std::size_t GetSlotCount() const { return slots.size(); }

	/** index는 GetSlotCount()보다 작아야 한다. 추가 순서이며 뒤의 자식이 위에 그려진다. */
	PanelSlot& GetSlotAt(std::size_t index);
	const PanelSlot& GetSlotAt(std::size_t index) const;

	std::size_t GetChildCount() const override { return slots.size(); }

	/** index번째 슬롯의 내용이다. GetSlotAt과 순서가 같다. */
	Widget& GetChildAt(std::size_t index) override;
	const Widget& GetChildAt(std::size_t index) const override;

protected:
	/** 이 패널을 부모로, newChild를 내용으로 하는 파생 슬롯을 만든다. nullptr를 반환하지 않는다. */
	virtual std::unique_ptr<PanelSlot> CreateSlot(std::unique_ptr<Widget> newChild) = 0;

	/** 자식을 더 받을 수 있으면 true다. 기본은 제한 없음이며, 자식 하나짜리 패널이 재정의한다. */
	virtual bool CanAddMoreChildren() const { return true; }

	/** 슬롯 설정으로 자식 자리를 정한다. 파생 패널이 반드시 구현한다. */
	void ArrangeChildren(const Geometry& allottedGeometry, std::vector<Geometry>& outChildGeometries) const override = 0;

private:
	// 추가 순서대로 보관한다. 슬롯이 자식을 소유한다.
	std::vector<std::unique_ptr<PanelSlot>> slots;
};
