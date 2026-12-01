#pragma once

class EditorSelection;
struct DebugDrawList;

/**
 * 선택한 GameObject의 메시는 선택 색, 자손의 메시는 자손 색 와이어로 debugDraws에 추가한다.
 * 선택이 없으면 아무것도 하지 않는다.
 */
void AppendSelectionHighlight(const EditorSelection& selection, DebugDrawList& debugDraws);
