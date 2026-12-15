#include "MinigameScreens.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include "Input/InputState.h"
#include <algorithm>
namespace BabyDoll::WidgetLogic {
bool MinigameScreens::Update(World *world, const MinigameFrame &frame) {
  const bool conveyorShown =
      frame.mode == "convpanel" && conveyor.Show(world, frame.conveyor);
  if (!conveyorShown)
    conveyor.Hide();
  const bool generatorShown =
      frame.mode == "generator" && generator.Show(world, frame.generator);
  if (!generatorShown)
    generator.Hide();
  return conveyorShown || generatorShown;
}

void MinigameScreens::Hide() {
  conveyor.Hide();
  generator.Hide();
}
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 게임 상태에서 이번 프레임 화면 값을 채운다. 규칙은 바꾸지 않는다.
// 발전기 커서(s.cursor)만 여기서 쓴다. 옛 화면이 하던 일을 그대로 옮긴 것이다.
bool BabyDollApplication::UpdateMinigameScreens(const InputState &input, float elapsed) {
  using namespace BabyDoll::WidgetLogic;
  MinigameFrame frame;
  auto &s = *levelScenario;
  const auto &m = s.mini;
  const auto *item = s.readID.empty() ? nullptr : s.Find(s.readID);
  // 개발자 도구의 '옛 미니게임 화면'을 켜면 새 화면을 모두 내린다.
  if (item && !legacyMinigameUi)
    frame.mode = m.mode;
  if (frame.mode == "convpanel") {
    auto &c = frame.conveyor;
    c.mini = &m;
    c.secondsLeft = m.running ? (std::max)(0.f, m.time) : item->mechanismSeconds;
    // 컨베이어 경보는 발전기 경보와 같은 시계를 쓴다. 이 장치가 울린 것만 본다.
    c.alarm = s.alarmTime > 0 && s.alarmSource == m.source && !s.Flag("alarm.generator");
    c.blueKey = GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]);
    c.pinkKey = GameKeyBindings::Name(inputAdapter.keys.RightFoot(soloControls));
    c.elapsed = elapsed;
  }
  if (frame.mode == "generator") {
    // 마우스 → 추적 칸 0~1. 지난 프레임 배치로 재므로 연 첫 프레임은 건너뛴다.
    if (auto p = input.GetMousePosition())
      if (auto point = minigameScreens.GeneratorTrackingPoint({float(p->x), float(p->y)}))
        s.cursor = *point;
    auto &g = frame.generator;
    g.mini = &m;
    g.cursor = s.cursor;
    g.trackRadius = item->puzzleTrackRadius;
    g.windowBase = item->puzzleWindow;
    g.windowBonus = item->puzzleWindowBonus;
    g.required = item->puzzleCount;
    g.drawCursor = OnlineActive();
    g.pressKey = GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]);
  }
  return minigameScreens.Update(GetWidgetWorld(), frame);
}
