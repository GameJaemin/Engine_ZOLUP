#pragma once

#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include "UI/PanelWidget.h"

#include <functional>
#include <memory>
#include <vector>

class ButtonSlot;
class Sprite;

/**
 * 왼쪽 버튼을 안에서 누르고 안에서 떼면 OnClicked를 부르는 패널이다. 자식은 하나까지 담는다.
 * 스프라이트 하나에 상태별 색을 곱해 그린다. 우선순위는 Disabled, Pressed, Hovered, Normal 순이다.
 */
class Button final : public PanelWidget
{
	// 내용
public:
	/** 내용을 붙이고 만든 슬롯을 빌려준다. 이미 내용이 있으면 실패하며, 실패 조건은 AddChild와 같다. */
	ButtonSlot* AddChildToButton(std::unique_ptr<Widget> newChild);

	bool CanAddMoreChildren() const override { return GetSlotCount() == 0; }

	// 클릭
public:
	/**
	 * 클릭되면 World Tick 전에 호출된다. 비어 있으면 아무것도 하지 않는다.
	 * 콜백 안에서 이 버튼을 지워도 되며, 버튼은 콜백 뒤에 자기 멤버를 쓰지 않는다.
	 */
	std::function<void()> OnClicked;

	/** 꺼진 버튼은 누름을 소비하지만 클릭하지 않는다. 기본은 켜짐이다. */
	void SetEnabled(bool newEnabled);
	bool IsEnabled() const { return isEnabled; }

	bool IsHovered() const { return isHovered; }
	bool IsPressed() const { return isPressed; }

	// 모양
public:
	/** nullptr이면 상태 색만으로 채운다. 파일을 찾지 못한(Missing) 스프라이트면 버튼 바탕을 그리지 않는다. */
	void SetSprite(std::shared_ptr<const Sprite> newSprite);
	const std::shared_ptr<const Sprite>& GetSprite() const { return sprite; }

	/** 상태별로 스프라이트에 곱하는 색이다. 선형 색 공간의 값이다. */
	void SetNormalColor(const Vector3& newColor);
	void SetHoveredColor(const Vector3& newColor);
	void SetPressedColor(const Vector3& newColor);
	void SetDisabledColor(const Vector3& newColor);
	const Vector3& GetNormalColor() const { return normalColor; }
	const Vector3& GetHoveredColor() const { return hoveredColor; }
	const Vector3& GetPressedColor() const { return pressedColor; }
	const Vector3& GetDisabledColor() const { return disabledColor; }

	/** 모든 상태에 같이 쓰는 불투명도다. 0은 완전히 투명, 1은 불투명이며 기본은 1이다. */
	void SetAlpha(float newAlpha);
	float GetAlpha() const { return alpha; }

	// 입력
public:
	bool OnMouseButtonDown(Key key, const Vector2& absolutePosition) override;
	void OnMouseButtonUp(Key key, const Vector2& absolutePosition) override;
	void OnMouseCaptureLost(Key key) override;
	void OnMouseEnter() override;
	void OnMouseLeave() override;

protected:
	std::unique_ptr<PanelSlot> CreateSlot(std::unique_ptr<Widget> newChild) override;
	Vector2 ComputeDesiredSize(float layoutScale) const override;
	void ArrangeChildren(const Geometry& allottedGeometry, std::vector<Geometry>& outChildGeometries) const override;
	void PaintSelf(WidgetDrawList& drawList) const override;

private:
	/** 지금 상태에 맞는 색이다. */
	const Vector3& GetCurrentColor() const;

	/** 내용의 슬롯이다. 내용이 없으면 nullptr이다. */
	const ButtonSlot* GetButtonSlot() const;

private:
	std::shared_ptr<const Sprite> sprite;
	// 스프라이트 없이도 상태가 구분되도록 점점 어둡게 둔다.
	Vector3 normalColor = { 1.0f, 1.0f, 1.0f };
	Vector3 hoveredColor = { 0.8f, 0.8f, 0.8f };
	Vector3 pressedColor = { 0.6f, 0.6f, 0.6f };
	Vector3 disabledColor = { 0.4f, 0.4f, 0.4f };
	float alpha = 1.0f;

	bool isEnabled = true;
	// 커서가 이 버튼이나 내용 위에 있다. WidgetLayer의 Enter, Leave로만 바뀐다.
	bool isHovered = false;
	// 왼쪽 버튼을 켜진 상태에서 눌러 아직 떼지 않았다.
	bool isPressed = false;
};
