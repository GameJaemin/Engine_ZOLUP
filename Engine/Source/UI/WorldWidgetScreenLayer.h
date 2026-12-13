#pragma once

#include "UI/WidgetDrawList.h"

#include <vector>

struct CameraViewInfo;
class Geometry;
class Widget;
class WidgetComponent;

/**
 * 플레이 중인 WidgetComponent를 빌려 그 위젯을 뷰포트마다 소속 객체 위치에 배치하고 그리는 층이다. World가 소유한다.
 * 위젯은 컴포넌트가 소유한다. 메인 스레드에서 사용한다.
 */
class WorldWidgetScreenLayer
{
public:
	WorldWidgetScreenLayer() = default;
	WorldWidgetScreenLayer(const WorldWidgetScreenLayer&) = delete;
	WorldWidgetScreenLayer& operator=(const WorldWidgetScreenLayer&) = delete;
	WorldWidgetScreenLayer(WorldWidgetScreenLayer&&) = delete;
	WorldWidgetScreenLayer& operator=(WorldWidgetScreenLayer&&) = delete;

	/** component를 맨 뒤에 등록한다. 이미 있으면 무시한다. WidgetComponent가 위젯을 만든 뒤 BeginPlay에서 부른다. */
	void AddComponent(WidgetComponent& component);

	/** 등록을 해제한다. 없으면 무시한다. WidgetComponent가 EndPlay에서 부른다. */
	void RemoveComponent(WidgetComponent& component);

	/**
	 * 등록된 위젯 중 켜져 있고 카메라 앞에 있는 것을 camera로 투영해 rootGeometry 안에 배치한다. 뷰포트마다 Paint 직전에 부른다.
	 * rootGeometry는 뷰포트 전체를 덮는 루트이며, 투영 결과는 그 위젯 기준 단위다.
	 */
	void Layout(const Geometry& rootGeometry, const CameraViewInfo& camera);

	/** 마지막 Layout이 배치한 위젯을 먼 것부터 drawList 뒤에 넣는다. */
	void Paint(WidgetDrawList& drawList) const;

private:
	struct PlacedWidget
	{
		const Widget* widget = nullptr;
		// 카메라 기준 앞쪽 거리(cm)다. 큰 것부터 그린다.
		float viewDepth = 0.0f;
	};

	// 비소유이며 등록 순서다. 컴포넌트는 EndPlay에서 스스로 빠지므로 목록에는 위젯이 있는 컴포넌트만 남는다.
	std::vector<WidgetComponent*> components;
	// Layout마다 다시 채운다. 같은 World를 여러 뷰포트가 보면 마지막 뷰포트 기준이므로 Layout 직후에 Paint한다.
	std::vector<PlacedWidget> placedWidgets;
};
