#pragma once

class EditorSelection;
struct DebugDrawList;

/**
 * 선택한 GameObject와 모든 자손의 메시를 같은 선택 색 외곽선으로 debugDraws에 추가한다.
 * 선택이 없으면 아무것도 하지 않는다.
 */
void AppendSelectionHighlight(const EditorSelection& selection, DebugDrawList& debugDraws);
