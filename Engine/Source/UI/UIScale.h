#pragma once

#include "Core/Math/Vector2.h"
#include "UI/Geometry.h"

// 게임 UI를 설계한 기준 해상도(픽셀)다. 엔진의 UI 배치와 에디터 디자이너 미리보기가 같은 값을 쓴다.
// 게임마다 바꿔야 하면 프로젝트 설정 파일에서 읽도록 옮긴다.
inline constexpr Vector2 UIDesignSize{ 1920.0f, 1080.0f };

/**
 * UI 영역 크기에 맞는 UI 배율이다. designSize 전체가 보이도록 가로와 세로 배율 중 작은 값을 쓴다.
 * 두 크기는 픽셀이며 designSize는 0보다 커야 한다. 영역이 0이어도 MinimumUIScale 이상을 반환한다.
 */
float ComputeUIScale(const Vector2& viewportSize, const Vector2& designSize);

/**
 * 뷰포트의 UI 영역을 덮는 루트 Geometry를 만든다. viewportPosition과 viewportSize는 뷰포트 출력 대상의 픽셀이며, 영역이 출력 대상 전체면 위치는 (0, 0)이다.
 * 루트 크기는 viewportSize / uiScale이며 위젯 기준 단위다. uiScale은 0보다 커야 한다.
 */
Geometry MakeRootGeometry(const Vector2& viewportPosition, const Vector2& viewportSize, float uiScale);
