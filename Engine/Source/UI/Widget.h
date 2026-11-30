#pragma once

class PanelSlot;
class PanelWidget;

/** 모든 UI 위젯의 기반이다. 메인 스레드에서 사용한다. 자식이 없는 위젯은 이 타입을 바로 상속한다. */
class Widget
{
	// 생성과 소멸
public:
	Widget() = default;
	virtual ~Widget() = default;

	Widget(const Widget&) = delete;
	Widget& operator=(const Widget&) = delete;
	Widget(Widget&&) = delete;
	Widget& operator=(Widget&&) = delete;

	// 부모
public:
	/** 이 위젯을 담은 슬롯을 빌려준다. 패널에 붙지 않았으면 nullptr이다. */
	PanelSlot* GetSlot() { return slot; }
	const PanelSlot* GetSlot() const { return slot; }

	/** 부모 패널을 빌려준다. 패널에 붙지 않았으면 nullptr이다. */
	PanelWidget* GetParent();
	const PanelWidget* GetParent() const;

	/** PanelSlot이 이 위젯을 담거나 내놓을 때만 호출한다. 게임 코드에서 직접 호출하지 않는다. */
	void SetSlot(PanelSlot* newSlot);

private:
	// 이 위젯을 소유한 슬롯이다. 비소유.
	PanelSlot* slot = nullptr;
};
