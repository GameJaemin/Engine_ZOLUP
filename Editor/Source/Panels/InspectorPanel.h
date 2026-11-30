#pragma once

#include "ObjectID.h"

#include <optional>
#include <string>

class Component;
class EditorSelection;
class GameObject;
class World;
struct ComponentTypeInfo;

class InspectorPanel
{
public:
	/**
	 * 호출자는 유효한 ImGui Context에서 NewFrame 이후, Render 전에 호출한다.
	 * 선택 객체가 없거나 삭제 예정이면 창 내부를 비워둔다.
	 * 호출 중 선택 객체를 실제 파괴하거나 컴포넌트 목록의 구조를 변경하지 않는다.
	 * Add Component 메뉴나 컴포넌트 머리글의 Remove Component에서 고른 변경은 요청으로만 남기며, 실제 변경은 ApplyPendingComponentChange가 한다.
	 */
	void Draw(EditorSelection& selection);

	/** 바로 앞 Draw에서 선택 객체의 이름이나 속성 값을 바꿨으면 true다. Draw를 시작할 때 비운다. */
	bool DidModifyWorld() const { return didModifyWorld; }

	/**
	 * Draw가 남긴 컴포넌트 추가 또는 제거 요청을 world에서 처리하고 비운다. 패널 순회가 끝난 뒤 호출한다.
	 * 대상 객체가 world에 없거나 삭제 예정이면 아무 일도 하지 않는다.
	 */
	void ApplyPendingComponentChange(World& world);

public:
	// ImGui 창 이름이다. 도킹 기본 배치도 이 이름으로 창을 찾으므로 같은 상수를 쓴다.
	static constexpr const char* WindowName = "Inspector";

private:
	/** 컴포넌트 목록 아래에 Add Component 버튼과 타입 메뉴를 그린다. 고른 타입은 요청으로만 남긴다. */
	void DrawAddComponentMenu(const GameObject& selected);

	/**
	 * 바로 앞에 그린 컴포넌트 머리글의 우클릭 메뉴를 그린다. Remove Component를 고르면 요청으로만 남긴다.
	 * typeInfo가 nullptr(등록되지 않은 타입)이거나, Transform이거나, 내부용 타입이면 항목을 잠근다.
	 */
	void DrawComponentContextMenu(const GameObject& selected, const ComponentTypeInfo* typeInfo, const Component& component);

private:
	enum class ComponentChangeKind : unsigned char { Add, Remove };

	/** Draw가 남긴 컴포넌트 변경 요청이다. 객체는 주소 대신 ID로 담아, 처리 시점에 객체가 사라졌으면 world에서 찾지 못하게 한다. */
	struct PendingComponentChange
	{
		ComponentChangeKind kind;
		ObjectID target;
		// 추가할 타입이거나 뗄 컴포넌트의 실제 타입이다. 등록부가 소유하며 nullptr가 아니다.
		const ComponentTypeInfo* type;
	};

	// 한 프레임에 하나만 받는다. 마우스로 메뉴 항목 두 개를 같은 프레임에 고를 수 없기 때문이다.
	std::optional<PendingComponentChange> pendingComponentChange;
	// Add Component 목록의 검색어다. 목록을 열 때마다 비운다.
	std::string addComponentFilter;
	// Draw 시작에서 비우고 편집이 적용되면 true로 둔다. 호출자가 세션에 알릴지 판단하는 데 쓴다.
	bool didModifyWorld = false;
};
