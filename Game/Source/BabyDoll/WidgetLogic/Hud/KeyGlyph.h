#pragma once
#include <array>
#include <string>
class CanvasPanelSlot;
class TextBlock;
struct Vector3;
namespace BabyDoll::WidgetLogic {
class WidgetScreen;
// 키캡 그림 위에 쓰는 키 이름 하나(발 차례 버튼, 초반 조작 안내의 작은 키).
//
// 위젯 파일에는 이름으로 이어진 글자 칸 세 개를 둔다.
//   <이름>      영문·숫자 (Barlow)
//   <이름>Dot   마침표 (Barlow, 아트가 크기·높이를 따로 맞췄다)
//   <이름>Wide  한글·화살표 (Noto, Barlow에 한글이 없다)
// 칸은 가로 가운데 정렬 + 내용 크기여야 한다. 칸 위치와 글자 크기는 위젯 파일 값이 기준이다.
class KeyGlyph {
public:
  // 칸 세 개를 찾는다. 하나라도 없으면 false(없는 이름은 FindWidget이 경고로 남긴다).
  bool Bind(WidgetScreen &screen, const std::string &name);
  // 키 이름(GameKeyBindings::Name)을 쓴다. 이름이 바뀔 때만 칸을 고르고, 글자가
  // maxWidth보다 넓으면 minSize까지 줄인다.
  void Set(const std::string &keyName, float maxWidth, float minSize);
  // 지금 쓰는 칸만 alpha로 보이고 나머지 칸은 숨긴다. Set 뒤에 부른다.
  void SetAlpha(float alpha);
  // 지금 쓰는 칸의 글자 색. 부르지 않으면 위젯 파일 색 그대로다.
  void SetColor(const Vector3 &color);
  // 칸 세 개를 위젯 파일 위치에서 가로로 dx만큼 옮긴다(키캡이 흔들릴 때 같이 움직인다).
  void SetShift(float dx);

private:
  enum Kind { Letter, Dot, Wide, Kinds };
  struct Slot {
    TextBlock *text = nullptr;
    CanvasPanelSlot *slot = nullptr;
    float left = 0, top = 0, size = 0;
  };
  std::array<Slot, Kinds> slots;
  // 지금 칸에 쓴 키 이름. 바뀔 때만 글자 크기를 다시 맞춘다.
  std::string shownName;
  Kind shownKind = Letter;
  bool hasName = false;
  float shift = 0;
};
} // namespace BabyDoll::WidgetLogic
