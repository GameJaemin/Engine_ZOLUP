#include "MinigameDifficulty.h"
#include "ContentScene.h"
#include <algorithm>

namespace LevelDesign {
namespace {
// 쉬움 수치. 기획 수치가 없어 정한 값이다(남은작업 문서 3-11).
constexpr int EasyGeneratorCount = 3;
constexpr float EasyWindowScale = 2, EasyConveyorScale = 2;
// 바늘 속도 배율. 0.5면 기본 0.8 → 0.4(한쪽 끝에서 반대쪽까지 1.25초 → 2.5초).
constexpr float EasyMarkerScale = .5f;
} // namespace

MiniGameTuning TuneMiniGame(const ContentItem &device, bool easy) {
  MiniGameTuning t;
  t.generatorCount = device.puzzleCount;
  t.window = device.puzzleWindow;
  t.windowBonus = device.puzzleWindowBonus;
  t.conveyorSeconds = device.mechanismSeconds;
  t.markerSpeed = device.puzzleMarkerSpeed;
  if (!easy)
    return t;
  // 장치가 이미 3칸 이하면 그대로 둔다.
  t.generatorCount = (std::min)(t.generatorCount, EasyGeneratorCount);
  // 판정 폭 + 보너스가 트랙 전체(1)를 넘지 않게 한다(ContentScene 검증과 같은 조건).
  t.window = (std::min)(t.window * EasyWindowScale, (std::max)(t.window, 1 - t.windowBonus));
  t.conveyorSeconds *= EasyConveyorScale;
  t.markerSpeed *= EasyMarkerScale;
  return t;
}
} // namespace LevelDesign
