#pragma once

#include <imgui.h>

struct CameraViewInfo;

/** 월드 Y=0 바닥에 1m 간격 선을 카메라 주변에만 그린다. 장면 깊이를 쓰지 않아 물체 위로 비쳐 보인다. ImGui 창을 그리는 중에 호출한다. */
void DrawFloorGrid(const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax);
