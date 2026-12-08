#pragma once

class ComponentVisualizerRegistry;

/** ReflectionCapture 아이콘과 선택 범위 상자 선(Show 이름 "Reflection Capture", 선택한 객체만)을 등록한다. 실패하면 false다. */
bool RegisterReflectionCaptureVisualizer(ComponentVisualizerRegistry& registry);
