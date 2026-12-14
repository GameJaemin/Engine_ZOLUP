#pragma once

class ComponentVisualizerRegistry;

/** 경로 곡선 선(Show 이름 "Spline")을 등록한다. 선택하지 않아도 그리고 선택하면 밝고 굵게 그린다. 실패하면 false다. */
bool RegisterSplineVisualizer(ComponentVisualizerRegistry& registry);
