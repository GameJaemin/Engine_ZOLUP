#pragma once

#include "Component/Component.h"
#include "GizmoDrawing.h"

#include <imgui.h>

#include <functional>
#include <set>
#include <string>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <utility>
#include <vector>

class EditorSelection;
class EditorVisibility;
class GameObject;
class World;
struct CameraViewInfo;

/** 객체와 지금 선택의 관계다. 선 표시 함수가 언제 그릴지 정할 때 쓴다. */
enum class VisualizerSelection
{
	None,
	// 이 객체가 선택돼 있다.
	Selected,
	// 이 객체는 선택되지 않았지만 선택된 조상이 있다.
	UnderSelected,
};

/** 컴포넌트 타입 하나의 에디터 표시다. drawIcon과 drawLines 중 하나 이상은 채운다. */
struct ComponentVisualizer
{
	// Show 팝업에서 이 선 표시를 켜고 끄는 항목 이름이다. 같은 이름의 표시는 함께 켜지고 꺼진다. drawLines가 있으면 비워 두지 않는다.
	std::string showName;
	// Show 팝업에서 이 선 표시가 들어갈 묶음 제목이다. 같은 showName의 표시는 같은 묶음이어야 한다. drawLines가 있으면 비워 두지 않는다.
	std::string showCategory;
	// 아이콘 모양을 center(ImGui 화면 좌표) 중심으로 그린다. 배경 원은 뷰포트가 그린다. 비어 있으면 아이콘이 없다.
	// 모양 좌표와 굵기는 배율 100% 기준 픽셀로 적고 scale(모니터 DPI 배율)을 곱한다.
	std::function<void(ImDrawList&, const ImVec2& center, ImU32 color, float scale)> drawIcon;
	// 이 컴포넌트의 아이콘을 둘 객체를 outTargets에 더한다. 아이콘 위치는 항상 이 함수로 정해진다.
	// 등록 때 비어 있으면 컴포넌트가 붙은 객체 하나를 더하는 함수로 채운다. drawIcon이 없으면 쓰지 않는다.
	std::function<void(const Component&, std::vector<const GameObject*>& outTargets)> iconTargets;
	// 선을 그린다. view는 이번 호출만의 복사본이라 색과 굵기를 정해서 그린다. 숨기거나 꺼진 객체에는 부르지 않는다. 비어 있으면 선이 없다.
	std::function<void(const Component&, GizmoView view, VisualizerSelection)> drawLines;
};

/** Show 팝업의 선 표시 묶음 하나다. */
struct VisualizerShowGroup
{
	std::string category;
	// 이 묶음의 showName을 처음 등록된 순서로 중복 없이 담는다.
	std::vector<std::string> showNames;
};

/**
 * 컴포넌트 타입별 ComponentVisualizer를 담는다. 에디터가 자기 표시를 먼저 등록하고, 게임은 그 뒤에 자기 컴포넌트를 등록한다.
 * EditorExtensionRegistry가 값으로 소유하며 Get으로 어디서든 빌려 쓴다. 한 번에 하나만 존재해야 하고 메인 스레드에서 사용한다.
 */
class ComponentVisualizerRegistry
{
	// 생성과 소멸
public:
	/** 이 등록부를 Get의 대상으로 등록한다. 이미 등록된 등록부가 있으면 안 된다. */
	ComponentVisualizerRegistry();

	/** Get의 등록을 해제한다. */
	~ComponentVisualizerRegistry();

	ComponentVisualizerRegistry(const ComponentVisualizerRegistry&) = delete;
	ComponentVisualizerRegistry& operator=(const ComponentVisualizerRegistry&) = delete;
	ComponentVisualizerRegistry(ComponentVisualizerRegistry&&) = delete;
	ComponentVisualizerRegistry& operator=(ComponentVisualizerRegistry&&) = delete;

	// 전역 접근
public:
	/** 등록된 등록부를 빌려준다. 등록부가 살아 있는 동안(EditorApplication 생성부터 소멸까지)만 호출한다. */
	static ComponentVisualizerRegistry& Get();

private:
	// 비소유. 생성자에서 등록하고 소멸자에서 비운다. 등록된 등록부가 없으면 nullptr이다.
	static ComponentVisualizerRegistry* instance;

	// 등록
public:
	/**
	 * T이거나 T의 파생인 컴포넌트에 visualizer를 쓴다. 같은 T를 두 번 등록했거나, 둘 다 비었거나,
	 * 선이 있는데 showName이나 showCategory가 비었거나, 이미 있는 showName을 다른 묶음으로 등록하면 false다.
	 */
	template <typename T>
	bool Register(ComponentVisualizer visualizer);

	// 조회
public:
	/**
	 * world에서 아이콘을 받을 객체와 그 표시를 모은다. 한 객체에 여럿이 맞으면 먼저 등록한 표시다.
	 * 지울 예정인 객체의 컴포넌트는 건너뛴다. 대상 객체의 숨김, 꺼짐, 화면 밖 검사는 호출자가 한다.
	 */
	std::unordered_map<const GameObject*, const ComponentVisualizer*> CollectIcons(const World& world) const;

	/** 선 표시를 묶음별로 돌려준다. 묶음과 이름 모두 처음 등록된 순서이며 Show 팝업이 이 순서로 나열한다. */
	const std::vector<VisualizerShowGroup>& GetShowGroups() const { return showGroups; }

	// 그리기
public:
	/**
	 * world의 객체마다 선 표시를 그린다. 지울 예정이거나, 숨겼거나, 꺼진 객체는 건너뛰고 hiddenShowNames에 든 이름도 건너뛴다.
	 * ImGui 창을 그리는 중에 호출한다. imageMin과 imageMax는 장면 이미지의 ImGui 화면 좌표다.
	 */
	void DrawLines(const World& world, const EditorSelection& selection, const EditorVisibility& visibility,
		const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax,
		const std::set<std::string>& hiddenShowNames) const;

private:
	struct Entry
	{
		std::type_index type;
		// component가 이 타입이거나 이 타입의 파생 타입이면 true를 반환한다.
		std::function<bool(const Component&)> isInstance;
		ComponentVisualizer visualizer;
	};

	bool AddEntry(std::type_index type, std::function<bool(const Component&)> isInstance, ComponentVisualizer visualizer);

	// 등록 순서다. 아이콘이 여럿 맞을 때 앞의 것이 이긴다.
	std::vector<Entry> entries;
	// 선 표시의 묶음과 showName을 처음 등록된 순서로 한 번씩 담는다. AddEntry가 채운다.
	std::vector<VisualizerShowGroup> showGroups;
};

template <typename T>
bool ComponentVisualizerRegistry::Register(ComponentVisualizer visualizer)
{
	static_assert(std::is_base_of_v<Component, T>, "T는 Component의 파생 타입이어야 한다.");
	return AddEntry(typeid(T), [](const Component& component) { return dynamic_cast<const T*>(&component) != nullptr; }, std::move(visualizer));
}
