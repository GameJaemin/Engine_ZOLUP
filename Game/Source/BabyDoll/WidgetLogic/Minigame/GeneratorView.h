#pragma once
#include "../Common/WidgetScreen.h"
#include "../Hud/KeyGlyph.h"
#include "CancelButton.h"
#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include <array>
#include <memory>
#include <optional>
#include <string>
class CanvasPanelSlot;
class ImageWidget;
class Sprite;
class World;
namespace LevelDesign {
struct MiniGame;
}
namespace BabyDoll::WidgetLogic {
// 이번 프레임에 발전기 화면에 보일 값. 규칙 상태는 읽기만 한다.
struct GeneratorFrame {
  const LevelDesign::MiniGame *mini = nullptr;
  // 추적 칸 안의 커서(0~1). 규칙이 판정에 쓰는 값과 같다.
  Vector2 cursor{.5f, .5f};
  // 장치 값(ContentItem). 점 위로 보는 거리(칸 한 변 = 1)와 판정 칸 폭.
  float trackRadius = .12f, windowBase = .08f, windowBonus = .14f;
  int required = 5;
  // 커서를 그림으로도 그릴지. 한 PC에서는 OS 커서가 보이므로 끄고, 온라인에서
  // 상대 커서를 보여 줄 때만 켠다.
  bool drawCursor = false;
  // 판정 키(P1 왼발) 이름.
  std::string pressKey;
  // 지난 프레임부터 흐른 시간(초). 비상등 회전에 쓴다.
  float elapsed = 0;
  // 마우스 위치(뷰포트 픽셀)와 왼쪽 버튼을 누르고 있는지. 취소 버튼 색에 쓴다.
  std::optional<Vector2> mouse;
  bool mouseDown = false;
};

// 발전기 위젯(WBP_Generator)에 규칙 상태를 옮긴다. 게임 규칙은 바꾸지 않는다.
// 칸 이름과 바꾸는 값은 위젯 폴더의 SOURCE.md에 있다.
class GeneratorView {
public:
  GeneratorView();
  ~GeneratorView();
  GeneratorView(const GeneratorView &) = delete;
  GeneratorView &operator=(const GeneratorView &) = delete;

  // world 위에 화면을 띄우고 frame 값으로 맞춘다. 위젯 파일이나 그림을 못
  // 읽으면 false이며 아무것도 띄우지 않는다.
  bool Show(World *world, const GeneratorFrame &frame);
  void Hide();
  // 뷰포트 픽셀 위치를 추적 칸 안 0~1 좌표로 바꾼다. 칸 밖이면 가장자리 값이다.
  // 화면이 떠 있지 않거나 아직 배치 전이면 nullopt.
  std::optional<Vector2> TrackingPoint(const Vector2 &absolute) const;
  // 화면이 떠 있고 absolute(뷰포트 픽셀)가 취소 버튼 안이면 true.
  bool CloseAt(const Vector2 &absolute) const;
  // 비상등이 도는 중인가(화면이 떠 있고 발전이 끝나기 전). 경고음을 같이 켠다.
  bool SirenOn() const { return sirenOn; }

private:
  bool Bind();
  // 위치를 코드가 정하는 칸. art는 위젯 파일에 적힌 자리(크기는 그대로 쓴다).
  struct Placed {
    ImageWidget *view = nullptr;
    CanvasPanelSlot *slot = nullptr;
    Margin art;
  };
  bool Find(Placed &placed, const char *name);
  static constexpr int Cells = 5;
  WidgetScreen screen;
  bool bound = false, bindFailed = false;
  Placed target, cursor, window, needle;
  // 추적 칸(TrackingGrid)과 타이밍 홈(TimingTrack)의 자리.
  ImageWidget *grid = nullptr;
  Margin gridRect, trackRect;
  // 배터리 칸. 필요 수가 칸 수보다 적으면(미니게임 난이도 쉬움) 보이는 칸을 틀 안에 고르게 다시 놓는다.
  std::array<Placed, Cells> cells{};
  int laidOutCells = Cells;
  void LayOutCells(int count);
  ImageWidget *completed = nullptr;
  // 판정 키캡 글자(TimingKey_Key, …Dot, …Wide, …Icon).
  KeyGlyph key;
  std::shared_ptr<const Sprite> cellOn, cellOff, windowWide, windowNarrow;
  // 원형 비상등(WarningLamp): 도는 시트, 꺼진 그림, 시트를 못 읽었을 때 쓰는 위젯 파일 그림.
  ImageWidget *siren = nullptr;
  Flipbook sirenFlipbook;
  std::shared_ptr<const Sprite> sirenOff, sirenStill;
  float clock = 0;
  bool sirenOn = false;
  CancelButton cancel;
};
} // namespace BabyDoll::WidgetLogic
