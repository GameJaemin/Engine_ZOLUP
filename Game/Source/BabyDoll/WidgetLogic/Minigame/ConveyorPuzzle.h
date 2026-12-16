#pragma once
#include <vector>
namespace BabyDoll::WidgetLogic {
// 컨베이어 제어판 규칙 중 배선 프리셋. 화면(ConveyorView)을 모른다.
//
// permutation[i]는 왼쪽 i번 전선이 도착하는 오른쪽 줄(0부터)이다. 프리셋은
// 아트가 그린 배선 그림(Wiring01~05)과 같은 연결이다. 원본 표는
// Game/Content/BabyDoll/UI/WidgetLogic/Minigame/Conveyor/SOURCE.md.

// 배선 그림 수와 그림 한 장의 전선 수.
constexpr int ConveyorPresetCount = 5;
constexpr int ConveyorPresetWires = 5;

// random으로 프리셋 하나를 골라 permutation을 채우고 true. 전선 수가
// 프리셋과 다르면 permutation을 그대로 두고 false.
bool PickConveyorPreset(std::vector<int> &permutation, unsigned random);
// permutation과 같은 배선 그림 번호(0부터). 없으면 -1이다(전선 수가 다르거나
// 프리셋을 쓰기 전에 저장된 판).
int FindConveyorPreset(const std::vector<int> &permutation);
} // namespace BabyDoll::WidgetLogic
