#pragma once
#include "../Common/WidgetScreen.h"
#include "KeyGlyph.h"
#include <array>
#include <memory>
#include <string>
class CanvasPanelSlot;
class ImageWidget;
class Sprite;
class TextBlock;
class World;
namespace BabyDoll::WidgetLogic {
// 맞게 누름 · 틀림 표시 시간과 흔들림. 맵 공통 수치(GameRulesComponent)
// footPressSeconds · footCorrectFlashSeconds · footMistakeFlashSeconds · footMistakeShake로
// 맵마다 바꾼다(UI 기획서 v2 31장: 코드에서 조절할 수 있게 변수로 둔다).
struct FootTurnTiming {
  // 맞게 눌렀을 때 누름 키캡을 보이는 시간(초). UI 기획서 v2 13장 "0.1초 눌리고".
  float press = .1f;
  // 맞게 눌렀을 때 흰 테두리 시간(초). 13·31장 CorrectFlashTime 0.15초(제안).
  float correct = .15f;
  // 틀렸을 때 빨간 테두리와 흔들림 시간(초). 기획서에 시간이 없어 아트 시안 뷰어 값.
  float mistake = .26f;
  // 틀렸을 때 버튼이 좌우로 흔들리는 폭(px, 1080p 기준). 0이면 흔들지 않는다(13장).
  float shake = 6;
};

// 이번 프레임에 발 차례 버튼에 보일 값. 발 판정은 PlayerMoveComponent가 하고
// 여기서는 읽기만 한다.
struct FootTurnFrame {
  // HUD 전체 페이드(0~1). 0이면 모두 숨긴다. HUD를 숨기는 조건은 부른 쪽이 정한다.
  float fade = 0;
  // false면 버튼을 그리지 않는다(혼자 하기 WASD 자유 이동).
  bool shown = true;
  // 다음에 눌러야 할 발(0 왼발 · P1, 1 오른발 · P2). -1이면 어느 발이든 된다.
  int nextFoot = -1;
  // 설정 "발 차례 안내 표시". 끄면 두 버튼을 모두 차례 그림으로 그린다.
  bool turnHint = true;
  // 맞게 걸은 걸음 수와 마지막으로 누른 발. 걸음 수가 늘면 그 발을 정답으로 깜빡인다.
  int stepCount = 0, lastFoot = -1;
  // 발마다 남은 실수 표시 시간(초). 값이 올라가면 그 발을 오답으로 깜빡인다.
  std::array<float, 2> mistakeTime{};
  // 버튼에 적을 키 이름(GameKeyBindings::Name).
  std::array<std::string, 2> keys;
  // 혼자 하기면 이름표에서 "P1 · " · "P2 · "를 뺀다.
  bool solo = false;
  // 지난 프레임부터 흐른 시간(초). 깜빡임에 쓴다.
  float elapsed = 0;
  FootTurnTiming timing;
};

// 발 차례 버튼 위젯(WBP_FootTurn)에 발 상태를 옮긴다. 칸 이름과 바꾸는 값은
// 위젯 폴더의 SOURCE.md에 있다.
//
// 위젯 층에는 엔진 순서 지정이 없어 나중에 붙인 것이 위로 간다. 그래서 한 번
// 붙이면 내리지 않고 알파로만 숨긴다. 그래야 나중에 여는 메뉴·미니게임 창
// 아래에 남는다.
class FootTurnView {
public:
  FootTurnView();
  ~FootTurnView();
  FootTurnView(const FootTurnView &) = delete;
  FootTurnView &operator=(const FootTurnView &) = delete;

  // frame 값으로 버튼을 맞춘다. 보일 것이 있으면 world 위에 붙인다. 이 화면이
  // 맡았으면 true이고, 위젯 파일·그림을 못 읽었으면 false다(부른 쪽이 옛
  // 버튼을 그린다).
  bool Show(World *world, const FootTurnFrame &frame);
  // 지난 Show에서 새로 붙였으면 true. 부른 쪽이 위에 있어야 할 층을 다시 올린다.
  bool JustShown() const { return justShown; }
  // 붙여 둔 채로 모든 칸을 투명하게 한다.
  void Clear();
  // 화면을 내린다. 붙인 World가 살아 있을 때 부른다.
  void Hide();

private:
  struct Key {
    ImageWidget *keycap = nullptr, *feedback = nullptr;
    // 흔들림: 키캡·테두리 칸과 위젯 파일의 가로 위치.
    CanvasPanelSlot *keycapSlot = nullptr, *feedbackSlot = nullptr;
    float keycapLeft = 0, feedbackLeft = 0, shift = 0;
    // 키 글자 칸 세 개(PNGlyph · PNGlyphDot · PNGlyphWide).
    KeyGlyph glyph;
    TextBlock *label = nullptr;
    // 위젯 파일의 이름표 문구("P1 · 왼발").
    std::string coopLabel;
    std::shared_ptr<const Sprite> idle, active, pressed;
  };
  bool Bind();
  // 버튼(키캡 · 테두리 · 키 글자)을 위젯 파일 위치에서 가로로 dx만큼 옮긴다. 이름표는 그대로.
  static void Shift(Key &key, float dx);
  WidgetScreen screen;
  bool bound = false, bindFailed = false, justShown = false;
  std::array<Key, 2> keys;
  std::shared_ptr<const Sprite> correctRim, mistakeRim;
  // 깜빡임: 지난 프레임 값과 비교해 정답·오답 순간을 잡는다.
  float clock = 0, pressUntil = -1, correctUntil = -1, mistakeStart = -1, mistakeUntil = -1;
  int correctFoot = -1, mistakeFoot = -1, shownSteps = -1;
  std::array<float, 2> shownMistakeTime{};
};
} // namespace BabyDoll::WidgetLogic
