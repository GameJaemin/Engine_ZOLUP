#include "ConveyorPuzzle.h"
#include <algorithm>
#include <array>
namespace BabyDoll::WidgetLogic {
namespace {
// 원본 Conveyor_Clean_20261215/Data/Connections.csv. 그곳은 1부터 센다.
constexpr std::array<std::array<int, ConveyorPresetWires>, ConveyorPresetCount>
    Presets{{
        {0, 4, 1, 3, 2}, // Wiring01: 1 5 2 4 3
        {2, 0, 1, 4, 3}, // Wiring02: 3 1 2 5 4
        {2, 4, 1, 0, 3}, // Wiring03: 3 5 2 1 4
        {2, 3, 1, 0, 4}, // Wiring04: 3 4 2 1 5
        {1, 3, 0, 4, 2}, // Wiring05: 2 4 1 5 3
    }};
} // namespace

bool PickConveyorPreset(std::vector<int> &permutation, unsigned random) {
  if (permutation.size() != ConveyorPresetWires)
    return false;
  const auto &preset = Presets[random % ConveyorPresetCount];
  std::copy(preset.begin(), preset.end(), permutation.begin());
  return true;
}

int FindConveyorPreset(const std::vector<int> &permutation) {
  if (permutation.size() != ConveyorPresetWires)
    return -1;
  for (int i = 0; i < ConveyorPresetCount; ++i)
    if (std::equal(Presets[i].begin(), Presets[i].end(), permutation.begin()))
      return i;
  return -1;
}
} // namespace BabyDoll::WidgetLogic
