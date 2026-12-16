#pragma once
#include "../Common/WidgetScreen.h"
#include "../Hud/KeyGlyph.h"
#include "CancelButton.h"
#include "Core/Math/Vector2.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
class ImageWidget;
class Sprite;
class TextBlock;
class World;
namespace LevelDesign {
struct MiniGame;
}
namespace BabyDoll::WidgetLogic {
// 이번 프레임에 컨베이어 제어판 화면에 보일 값. 규칙 상태는 읽기만 한다.
struct ConveyorFrame {
  const LevelDesign::MiniGame *mini = nullptr;
  // 남은 시간(초). 판이 시작되기 전에는 제한 시간이다.
  float secondsLeft = 0;
  // 세 번째 실수로 경보가 울리는 중이면 true. 경고등이 모두 켜진다.
  bool alarm = false;
  // 파랑 불(P1 왼발)과 핑크 불(P2 오른발) 판에 적을 키 이름. 마침표는 ".".
  std::string blueKey, pinkKey;
  // 지난 프레임부터 흐른 시간(초). 경고등 넘기기와 오답 깜빡임에 쓴다.
  float elapsed = 0;
  // 마우스 위치(뷰포트 픽셀)와 왼쪽 버튼을 누르고 있는지. 취소 버튼 색에 쓴다.
  std::optional<Vector2> mouse;
  bool mouseDown = false;
};

// 컨베이어 제어판 위젯(WBP_Conveyor)에 규칙 상태를 옮긴다. 게임 규칙은
// 바꾸지 않는다. 칸 이름과 바꾸는 값은 위젯 폴더의 SOURCE.md에 있다.
class ConveyorView {
public:
  ConveyorView();
  ~ConveyorView();
  ConveyorView(const ConveyorView &) = delete;
  ConveyorView &operator=(const ConveyorView &) = delete;

  // world 위에 화면을 띄우고 frame 값으로 맞춘다. 위젯 파일을 못 읽으면
  // false이며 아무것도 띄우지 않는다.
  bool Show(World *world, const ConveyorFrame &frame);
  // 화면을 내린다. 붙인 World가 살아 있을 때 부른다.
  void Hide();
  // 화면이 떠 있고 absolute(뷰포트 픽셀)가 취소 버튼 안이면 true.
  bool CloseAt(const Vector2 &absolute) const;

private:
  bool Bind();
  struct Row {
    ImageWidget *inputPlate = nullptr;
    ImageWidget *lamp = nullptr;
    ImageWidget *outputPlate = nullptr;
    // 오른쪽 키캡 글자(OutputN_Key, …Dot, …Wide, …Icon).
    KeyGlyph key;
  };
  static constexpr int Rows = 5, Alarms = 3;
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  ImageWidget *wires = nullptr;
  TextBlock *timer = nullptr;
  // 누를 사람 안내. 위젯 문구의 {key}를 그 색의 발 키 이름으로 바꾼다. 없어도 된다.
  TextBlock *legendBlue = nullptr, *legendPink = nullptr;
  std::string legendBlueFormat, legendPinkFormat;
  std::array<Row, Rows> rows;
  std::array<ImageWidget *, Alarms> alarms{};
  std::array<std::shared_ptr<const Sprite>, Rows> wireSprites;
  std::shared_ptr<const Sprite> inputIdle, inputCorrect, inputWrong, lampBlue,
      lampPink, outputBlue, outputPink;
  std::array<Flipbook, Alarms> alarmFlipbooks;
  CancelButton cancel;
  // 오답 깜빡임: 지금 보이는 판과 그 실수 수, 깜빡임이 끝나는 시각.
  std::string shownSource;
  int shownMisses = 0;
  bool shownAlarm = false;
  float clock = 0, wrongUntil = -1;
};
} // namespace BabyDoll::WidgetLogic
