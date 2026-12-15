#include "MinigameScreens.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include <algorithm>
namespace BabyDoll::WidgetLogic {
bool MinigameScreens::Update(World *world, const MinigameFrame &frame) {
  if (frame.mode == "convpanel" && conveyor.Show(world, frame.conveyor))
    return true;
  conveyor.Hide();
  return false;
}

void MinigameScreens::Hide() { conveyor.Hide(); }
} // namespace BabyDoll::WidgetLogic

// 메인 연결: 게임 상태에서 이번 프레임 화면 값을 채운다. 규칙은 바꾸지 않는다.
bool BabyDollApplication::UpdateMinigameScreens(float elapsed) {
  using namespace BabyDoll::WidgetLogic;
  MinigameFrame frame;
  const auto &s = *levelScenario;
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
  return minigameScreens.Update(GetWidgetWorld(), frame);
}
