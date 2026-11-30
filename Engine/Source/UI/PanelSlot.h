#pragma once

#include "UI/Widget.h"

#include <memory>

class PanelWidget;

/** 패널 안 자식 하나의 자리다. 자식을 소유하며, 패널 종류별 배치 정보는 파생 슬롯이 가진다. */
class PanelSlot
{
	// 생성과 소멸
public:
	/** parentPanel은 이 슬롯을 소유하는 패널이다. newContent는 비어 있으면 안 된다. */
	PanelSlot(PanelWidget& parentPanel, std::unique_ptr<Widget> newContent);
	virtual ~PanelSlot() = default;

	PanelSlot(const PanelSlot&) = delete;
	PanelSlot& operator=(const PanelSlot&) = delete;
	PanelSlot(PanelSlot&&) = delete;
	PanelSlot& operator=(PanelSlot&&) = delete;

	// 부모와 자식
public:
	PanelWidget& GetParent() { return parent; }
	const PanelWidget& GetParent() const { return parent; }

	/** 담은 자식을 빌려준다. ReleaseContent 뒤에는 호출하지 않는다. */
	Widget& GetContent() { return *content; }
	const Widget& GetContent() const { return *content; }

	/** 자식을 꺼내 소유권을 돌려준다. PanelWidget만 호출하며, 호출 뒤 슬롯을 바로 파괴한다. */
	std::unique_ptr<Widget> ReleaseContent();

private:
	// 이 슬롯을 소유한 패널이다. 슬롯보다 오래 산다.
	PanelWidget& parent;
	std::unique_ptr<Widget> content;
};
