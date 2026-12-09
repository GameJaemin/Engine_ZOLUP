#pragma once

#include "Core/Math/Vector2.h"
#include "Input/Key.h"
#include "UI/Geometry.h"
#include "UI/WidgetDrawList.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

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

	// 이름
public:
	/** FindWidget이 찾는 이름이다. 코드로 만든 위젯은 비어 있다. UI 파일 안에서 유일한지는 에디터가 지킨다. */
	const std::string& GetName() const { return name; }
	void SetName(std::string newName) { name = std::move(newName); }

private:
	std::string name;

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

	// 자식
public:
	/** 자식 위젯 수다. 자식을 가질 수 없는 위젯은 0이다. */
	virtual std::size_t GetChildCount() const { return 0; }

	/** index번째 자식을 빌려준다. index는 GetChildCount()보다 작아야 한다. */
	virtual Widget& GetChildAt(std::size_t index);
	virtual const Widget& GetChildAt(std::size_t index) const;

	// 레이아웃
public:
	/**
	 * 자식부터 원하는 크기를 계산해 저장한다. 레이아웃 때 루트 위젯에 호출한다.
	 * layoutScale은 위젯 기준 단위 1이 절대 좌표 몇 픽셀인지이며 0보다 크다.
	 */
	void Prepass(float layoutScale);

	/** 마지막 Prepass에서 계산한 원하는 크기다. 위젯 기준 단위다. */
	const Vector2& GetDesiredSize() const { return desiredSize; }

	/** allottedGeometry를 이 위젯의 배치 결과로 저장하고 자식을 배치한다. Prepass 뒤에 루트 위젯에 호출한다. */
	void Layout(const Geometry& allottedGeometry);

	/** 마지막 Layout에서 받은 배치 결과다. Layout 전에는 크기 0, 항등 변환이다. */
	const Geometry& GetCachedGeometry() const { return cachedGeometry; }

protected:
	/**
	 * 자식의 원하는 크기가 이미 계산된 상태에서 이 위젯의 원하는 크기를 위젯 기준 단위로 반환한다.
	 * layoutScale은 글자처럼 화면 픽셀에 맞춰 재야 하는 위젯이 쓴다.
	 */
	virtual Vector2 ComputeDesiredSize(float layoutScale) const = 0;

	/**
	 * 자식마다 Geometry를 계산해 자식 순서대로 outChildGeometries에 넣는다. 호출될 때 비어 있다.
	 * 자식이 없는 위젯은 아무것도 넣지 않는다.
	 */
	virtual void ArrangeChildren(const Geometry&, std::vector<Geometry>&) const {}

private:
	// 위젯 기준 단위다. Prepass 전에는 0이다.
	Vector2 desiredSize;

	// 마지막 Layout 결과다. 입력 판정과 그리기가 읽는다.
	Geometry cachedGeometry;

	// 그리기
public:
	/** 이 위젯과 자손의 그리기 요소를 아래에서 위 순서로 drawList 뒤에 넣는다. Layout 뒤에 루트 위젯에 호출한다. */
	void Paint(WidgetDrawList& drawList) const;

protected:
	/** 이 위젯 자신의 그리기 요소를 drawList 뒤에 넣는다. 자식은 넣지 않는다. 자리는 GetCachedGeometry로 읽는다. */
	virtual void PaintSelf(WidgetDrawList&) const {}

	// 입력
public:
	/**
	 * 마우스 버튼을 이 위젯이나 자손 위에서 눌렀을 때 호출된다. absolutePosition은 절대 좌표 픽셀이다.
	 * 처리했으면 true를 반환한다. 그러면 뗄 때까지 이 위젯이 그 버튼을 가지며 게임은 그 버튼 입력을 받지 않는다.
	 * false면 부모에게 넘어간다. false를 반환할 때는 위젯을 붙이거나 떼지 않는다.
	 */
	virtual bool OnMouseButtonDown(Key, const Vector2&) { return false; }

	/** OnMouseButtonDown에서 true를 반환한 뒤 그 버튼을 떼면 호출된다. 커서가 이 위젯 밖이어도 호출된다. */
	virtual void OnMouseButtonUp(Key, const Vector2&) {}

	/** 버튼을 가진 동안 뗌을 받지 못한 채 가져감이 끝나면 호출된다. 예: 뷰포트가 입력을 더 주지 않음. */
	virtual void OnMouseCaptureLost(Key) {}

	/** 커서가 이 위젯이나 자손 위로 들어오면 호출된다. 이 안에서 위젯을 붙이거나 떼지 않는다. */
	virtual void OnMouseEnter() {}

	/**
	 * 커서가 이 위젯과 자손 밖으로 나가거나, 이 층이 입력을 더 받지 않으면 호출된다.
	 * 트리에서 빠진 위젯에는 호출되지 않는다. 이 안에서 위젯을 붙이거나 떼지 않는다.
	 */
	virtual void OnMouseLeave() {}
};
