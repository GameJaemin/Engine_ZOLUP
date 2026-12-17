#pragma once
#include "Core/Math/Vector2.h"
#include <functional>
#include <optional>
class InputState;
struct PlayerUi;
// UI 기획서 v2 25장 키 매핑: 플레이어 색으로 묶어 보여 준다.
// 줄 순서: P1(파랑) 왼발 · 상호작용 → P2(핑크) 오른발 → 솔로 키 → 기본 키로 초기화.
namespace KeyBindingLayout {
int RowCount();
// 줄에 놓인 GameKeyBindings 동작. 마지막 줄은 GameKeyBindings::Count(초기화)다.
int Action(int row);
int RowOf(int action);
} // namespace KeyBindingLayout
// cursor: 뷰포트 마우스 위치. 가리키면 고르고 클릭하면 Enter와 같다.
// rowAt: cursor 아래 줄을 찾는다(없으면 -1). 메뉴 화면의 위젯 배치로 찾는 함수를 넘긴다.
// closeAt: cursor가 "Esc 닫기" 칸 위인지. 그 칸 클릭은 Esc와 같다(키 입력 대기 중에는 아님).
bool HandleKeyBindingMenu(PlayerUi &ui, const InputState &input,
                          std::optional<Vector2> cursor,
                          const std::function<int(Vector2)> &rowAt,
                          const std::function<bool(Vector2)> &closeAt);
