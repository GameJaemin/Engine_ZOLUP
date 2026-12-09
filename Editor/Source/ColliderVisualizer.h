#pragma once

class ComponentVisualizerRegistry;

/** 콜라이더 범위 선(Show 이름 "Collider", 선택한 객체와 그 자손)을 등록한다. 선은 물리 바디와 같은 배치와 크기다. 실패하면 false다. */
bool RegisterColliderVisualizer(ComponentVisualizerRegistry& registry);
