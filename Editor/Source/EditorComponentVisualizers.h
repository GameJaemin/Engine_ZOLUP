#pragma once

class ComponentVisualizerRegistry;

/** 에디터가 엔진 컴포넌트에 쓰는 표시(Camera, Light, AudioListener, Audio, ReflectionCapture 아이콘과 Light, ReflectionCapture, Collider 선)를 등록한다. 게임 표시보다 먼저 호출한다. 하나라도 실패하면 false다. */
bool RegisterEditorComponentVisualizers(ComponentVisualizerRegistry& registry);
