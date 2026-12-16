#pragma once
#include "../Common/WidgetScreen.h"
#include "Core/Math/Margin.h"
#include "Core/Math/Vector2.h"
#include "Core/Math/Vector3.h"
#include <string>
class CanvasPanelSlot;
class ImageWidget;
class TextBlock;
class Widget;
// 메뉴 위젯 화면들이 같이 쓰는 칸과 색. 칸 이름은 위젯 폴더의 SOURCE.md에 있다.
namespace BabyDoll::WidgetLogic::MenuParts {
// 위젯 기본값에 없는 상태 색(선형). 아트 Hover 시안과 탭 시안에서 가져왔다.
inline const Vector3 Body{0.838799f, 0.799103f, 0.693872f};
inline const Vector3 Hover{0.846873f, 0.921582f, 0.879622f};
inline const Vector3 Accent{0.83077f, 0.584078f, 0.274677f};
// 되돌리기 확인 대기. 옛 메뉴의 빨강(HudStyle Red)과 같다.
inline const Vector3 Warning{.85f, .10f, .12f};

// 폭이 바뀌는 판의 9-slice 테두리(그림 픽셀)와 가장 좁은 폭. 아트 판은 모서리 반지름이 약 4px이고
// 키캡은 안쪽 음영 2px이 더 있어 6px을 늘리지 않는다. 가장 좁은 폭은 아트에서 가장 좁은 판이다
// (키캡 46, 키 입력 대기 103, 설정 값 칸 132).
inline constexpr Margin KeyCapSlice{6, 6, 6, 6}, ValueSlice{6, 6, 6, 6};
inline constexpr float KeyCapMinWidth = 46, CaptureMinWidth = 103, ValueMinWidth = 132;

// 캔버스 안 칸의 슬롯과 위젯 파일에 적힌 자리.
struct Placed {
  CanvasPanelSlot *slot = nullptr;
  Margin art;
  // widget이 없거나 캔버스 안이 아니면 false.
  bool Bind(Widget *widget);
};

// 화면 공통 칸: 아래 조작 안내(ControlHint)와 오른쪽 아래 "Esc 닫기"(Close).
struct Chrome {
  TextBlock *hint = nullptr;
  Widget *close = nullptr;
  bool Bind(WidgetScreen &screen, bool hasClose);
  // 안내 글자를 쓴다. 알파는 WidgetScreen::ResetAlpha가 맞춘다.
  void Apply(const std::string &hintText);
  bool CloseAt(const Vector2 &absolute) const;
};

// 키캡: 바탕 그림 + 키 이름 칸 두 개(영문 Barlow `…Text`, 한글 Noto `…Label`)와 그림 칸 `…Icon` 중 하나.
// 그림 칸은 마우스 왼쪽·오른쪽 버튼(HudStyle::MouseKeyIcon 밝은 그림)에 쓰고 글자 색으로 칠한다.
// 판 가운데에 붙어 있고 높이는 위젯 파일 값, 폭은 그림 비율대로 맞춘다.
struct KeyCap {
  Widget *panel = nullptr;
  Placed place;
  ImageWidget *plate = nullptr;
  TextBlock *text = nullptr, *label = nullptr;
  ImageWidget *icon = nullptr;
  Placed iconPlace;
  // 지금 그림 칸에 건 그림 경로. 바뀔 때만 다시 건다.
  std::string shownIcon;
  // 위젯 파일의 글자 색. 키 입력 대기처럼 색을 바꾼 뒤 되돌릴 때 쓴다.
  Vector3 textColor, labelColor;
  bool Bind(WidgetScreen &screen, const std::string &panelName, const std::string &plateName,
            const std::string &textName, const std::string &labelName, const std::string &iconName);
  // 이름을 쓰고 판을 글자 폭에 맞게 늘려 칸 폭을 바꾼다. 칸 위치는 그대로다.
  // color가 있으면 글자(그림)를 그 색으로 쓴다. iconPath가 있으면 이름 대신 그 그림을 쓴다
  // (시작 메뉴의 "마우스로 둘러보기"). 정한 폭을 돌려준다.
  float Set(const std::string &name, const SlicedPlate &plate, float fade,
            const Vector3 *color = nullptr, const char *iconPath = nullptr);
  void Hide();
  // 판 폭 = 글자 폭 + 이만큼. 아트 키캡(S 46, 마우스 79, 누르고 있기 122)에 맞춘 값.
  static constexpr float Padding = 16;
};

// ASCII 밖 글자(한글 등)가 있으면 true. 그런 이름은 한글 글꼴 칸에 쓴다.
bool NeedsWideFont(const std::string &text);
} // namespace BabyDoll::WidgetLogic::MenuParts
