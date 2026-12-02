#pragma once

class EditorSelection;
struct CameraViewInfo;
struct ImVec2;

/**
 * 선택한 GameObject의 Point, Spot, Directional 라이트 범위와 방향을 뷰포트 이미지 위에 선으로 그린다.
 * ImGui 창을 그리는 중에 호출한다. imageMin과 imageMax는 장면 이미지의 ImGui 화면 좌표다.
 * 선은 장면 물체에 가려지지 않는다.
 */
void DrawSelectedLightGizmo(const EditorSelection& selection, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax);
