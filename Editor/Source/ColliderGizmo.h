#pragma once

class EditorSelection;
class EditorVisibility;
struct CameraViewInfo;
struct ImVec2;

/**
 * 선택한 GameObject와 모든 자손의 콜라이더를 물리 바디와 같은 배치와 크기로 뷰포트 이미지 위에 선으로 그린다.
 * ImGui 창을 그리는 중에 호출한다. imageMin과 imageMax는 장면 이미지의 ImGui 화면 좌표다.
 * 에디터에서 숨긴 객체는 건너뛰며 선은 장면 물체에 가려지지 않는다.
 */
void DrawSelectedColliderGizmo(const EditorSelection& selection, const EditorVisibility& visibility, const CameraViewInfo& cameraViewInfo, const ImVec2& imageMin, const ImVec2& imageMax);
