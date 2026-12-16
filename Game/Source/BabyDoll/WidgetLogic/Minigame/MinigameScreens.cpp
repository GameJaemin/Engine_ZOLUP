#include "MinigameScreens.h"
#include "../../BabyDollApplication.h"
#include "../../GameKeyBindings.h"
#include "../../MinigameDifficulty.h"
#include "../../PlayerUi.h"
#include "Input/InputState.h"
#include "Input/Key.h"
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

bool MinigameScreens::CloseAt(const Vector2 &absolute) const {
  return conveyor.CloseAt(absolute) || generator.CloseAt(absolute);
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
  // 취소 버튼: 마우스 왼쪽으로 누르면 Esc와 같다(메뉴 "Esc 닫기"와 같은 방식).
  // 지난 프레임 배치로 판정하므로 연 첫 프레임은 건너뛴다.
  // 같은 프레임에 DrawScenario가 빈 입력(elapsed 0)으로 한 번 더 부른다. 그때 마우스를
  // 새로 읽으면 마우스가 없는 것으로 보여 취소 버튼 밝기가 바로 풀리므로, 앞 호출 값을 쓴다.
  if (elapsed > 0) {
    minigameMouse.reset();
    if (auto p = input.GetMousePosition())
      minigameMouse = Vector2{float(p->x), float(p->y)};
    minigameMouseDown = input.IsKeyDown(Key::MouseLeft);
  }
  const std::optional<Vector2> mouse = minigameMouse;
  const bool mouseDown = minigameMouseDown;
  if (mouse && minigameScreens.CloseAt(*mouse))
    for (const auto &e : input.GetFrameEvents())
      if (e.type == KeyEventType::Pressed && e.key == Key::MouseLeft) {
        s.intents.push_back("close");
        break;
      }
  // 설정 '미니게임 난이도'를 반영한 값. 규칙(StepScenario)과 같은 함수다.
  const bool easy = playerUi && playerUi->easyMinigame;
  if (frame.mode == "convpanel") {
    auto &c = frame.conveyor;
    c.mini = &m;
    c.secondsLeft = m.running ? (std::max)(0.f, m.time) : LevelDesign::TuneMiniGame(*item, easy).conveyorSeconds;
    // 컨베이어 경보는 발전기 경보와 같은 시계를 쓴다. 이 장치가 울린 것만 본다.
    c.alarm = s.alarmTime > 0 && s.alarmSource == m.source && !s.Flag("alarm.generator");
    c.blueKey = GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]);
    c.pinkKey = GameKeyBindings::Name(inputAdapter.keys.RightFoot(soloControls));
    c.elapsed = elapsed;
    c.mouse = mouse;
    c.mouseDown = mouseDown;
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
    const auto tuning = LevelDesign::TuneMiniGame(*item, easy);
    g.windowBase = tuning.window;
    g.windowBonus = tuning.windowBonus;
    g.required = tuning.generatorCount;
    g.drawCursor = OnlineActive();
    g.pressKey = GameKeyBindings::Name(inputAdapter.keys[GameKeyBindings::LeftFoot]);
    g.elapsed = elapsed;
    g.mouse = mouse;
    g.mouseDown = mouseDown;
  }
  const bool shown = minigameScreens.Update(GetWidgetWorld(), frame);
  // 비상등 경고음: 새 화면의 비상등이 도는 동안만 1초 루프(아트 Siren.json, 완료·취소 때 멈춤).
  audio.UpdateLoop("generator_siren", {}, minigameScreens.GeneratorSirenOn());
  return shown;
}
