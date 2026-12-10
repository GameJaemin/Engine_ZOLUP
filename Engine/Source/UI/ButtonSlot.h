#pragma once

#include "Core/Math/Margin.h"
#include "UI/Alignment.h"
#include "UI/PanelSlot.h"

#include <memory>

class Button;

/** Button 안 내용의 배치 정보다. */
class ButtonSlot : public PanelSlot
{
	// 생성
public:
	ButtonSlot(Button& parentButton, std::unique_ptr<Widget> newContent);

	// 배치
public:
	/** 버튼 가장자리와 내용 사이의 거리다. 위젯 기준 단위이며 기본은 좌우 4, 위아래 2다. */
	const Margin& GetPadding() const { return padding; }
	void SetPadding(const Margin& newPadding);

	/** 기본은 가운데다. */
	HorizontalAlignment GetHorizontalAlignment() const { return horizontalAlignment; }
	void SetHorizontalAlignment(HorizontalAlignment newAlignment);

	/** 기본은 가운데다. */
	VerticalAlignment GetVerticalAlignment() const { return verticalAlignment; }
	void SetVerticalAlignment(VerticalAlignment newAlignment);

private:
	// 기본값은 UMG UButtonSlot과 같다.
	Margin padding{ 4.0f, 2.0f, 4.0f, 2.0f };
	HorizontalAlignment horizontalAlignment = HorizontalAlignment::Center;
	VerticalAlignment verticalAlignment = VerticalAlignment::Center;
};
