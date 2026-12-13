#pragma once

#include "Component.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"

#include <memory>

class Widget;
class WidgetTree;

/**
 * 플레이 중 UI 파일로 만든 위젯을 소속 객체 위치에 맞춰 화면에 띄운다. 위젯은 HUD 아래에 그려지고 입력을 받지 않는다.
 */
class WidgetComponent : public Component
{
public:
	WidgetComponent();
	// unique_ptr<Widget>이 전방 선언만으로 컴파일되도록 소멸자를 cpp에 둔다.
	~WidgetComponent() override;

	/**
	 * 플레이 중 만든 위젯을 빌려준다. 플레이 전, UI 파일이 없거나 Missing이거나 만들지 못했으면 nullptr이다.
	 * 게임 코드는 FindWidget으로 글자 같은 값을 바꾼다. EndPlay 뒤에는 쓰지 않는다.
	 */
	Widget* GetWidget() { return widget.get(); }
	const Widget* GetWidget() const { return widget.get(); }

	/** 쓸 수 있는 UI 파일이면 위젯을 만들고 World의 WorldWidgetScreenLayer에 등록한다. */
	void BeginPlay() override;

	/** 층에서 빼고 위젯을 지운다. */
	void EndPlay() override;

	/** 띄울 UI 파일이다. nullptr이면 아무것도 띄우지 않는다. 플레이 중에 바꾸면 다음 BeginPlay부터 적용하고 지금 위젯은 그대로 둔다. */
	const std::shared_ptr<const WidgetTree>& GetWidgetTree() const { return widgetTree; }
	void SetWidgetTree(std::shared_ptr<const WidgetTree> newWidgetTree);

	/** 위젯을 붙일 점이다. 소속 객체 기준 위치(cm)이며 객체의 회전과 배율을 따른다. 유한한 값만 받고, 아니면 바꾸지 않고 false다. */
	Vector3 GetOffset() const { return offset; }
	bool SetOffset(const Vector3& newOffset);

	/** 위젯 크기(위젯 단위)다. 0이면 위젯이 원하는 크기를 쓴다. 각 축이 유한한 0 이상일 때만 받고, 아니면 false다. */
	Vector2 GetDrawSize() const { return drawSize; }
	bool SetDrawSize(const Vector2& newDrawSize);

	/** 위젯의 어느 점을 붙일 점에 맞출지다. (0, 0)은 왼쪽 위, (1, 1)은 오른쪽 아래다. 유한한 값만 받고, 아니면 false다. */
	Vector2 GetPivot() const { return pivot; }
	bool SetPivot(const Vector2& newPivot);

	/** 표시 여부다. 끄면 소속 객체를 끄지 않고 이 위젯만 숨긴다. 기본값은 true다. */
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return isEnabled; }

private:
	// BeginPlay에서 만들고 EndPlay에서 지운다. 있을 때만 층에 등록되어 있다.
	std::unique_ptr<Widget> widget;
	std::shared_ptr<const WidgetTree> widgetTree;
	Vector3 offset{ 0.0f, 0.0f, 0.0f };
	// 0이면 그 축은 위젯이 원하는 크기를 쓴다.
	Vector2 drawSize{ 0.0f, 0.0f };
	Vector2 pivot{ 0.5f, 0.5f };
	bool isEnabled = true;
};
