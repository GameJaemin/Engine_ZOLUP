#pragma once

class ComponentVisualizerRegistry;

/** Light 아이콘(LightComponent)과 Point, Spot, Directional 범위 선(Show 이름 "Light", 선택한 객체만)을 등록한다. 하나라도 실패하면 false다. */
bool RegisterLightVisualizers(ComponentVisualizerRegistry& registry);
