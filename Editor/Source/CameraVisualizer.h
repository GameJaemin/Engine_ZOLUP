#pragma once

class ComponentVisualizerRegistry;

/** Camera 아이콘과 시야 범위 선(Show 이름 "Camera", 선택한 객체만)을 등록한다. 실패하면 false다. */
bool RegisterCameraVisualizer(ComponentVisualizerRegistry& registry);
