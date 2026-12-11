#pragma once
#include "Core/Math/Vector2.h"
#include <optional>
class InputState;
struct PlayerUi;
// UI 기획서 v2 25장 키 매핑: 플레이어 색으로 묶어 보여 준다.
// 줄 순서: P1(파랑) 왼발 · 상호작용 → P2(핑크) 오른발 → 솔로 키 → 기본 키로 초기화.
namespace KeyBindingLayout {
enum Group { P1, P2, Solo, Reset };
int RowCount();
// 줄에 놓인 GameKeyBindings 동작. 마지막 줄은 GameKeyBindings::Count(초기화)다.
int Action(int row);
int RowOf(int action);
Group GroupOf(int row);
// 1920×1080 캔버스 위 칸 왼쪽 위.
Vector2 Position(int row);
Vector2 GroupPosition(Group group);
inline constexpr float RowWidth = 500, RowStep = 56;
int RowAt(Vector2 point);
} // namespace KeyBindingLayout
// cursor: 메뉴 위 마우스 위치(1920×1080). 가리키면 고르고 클릭하면 Enter와 같다.
bool HandleKeyBindingMenu(PlayerUi &ui, const InputState &input,
                          std::optional<Vector2> cursor = std::nullopt);
