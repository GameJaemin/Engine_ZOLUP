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

// 키캡: 바탕 그림 + 키 이름 칸 두 개(영문 Barlow `…Text`, 한글 Noto `…Label`) 중 하나.
struct KeyCap {
  Widget *panel = nullptr;
  Placed place;
  ImageWidget *plate = nullptr;
  TextBlock *text = nullptr, *label = nullptr;
  // 위젯 파일의 글자 색. 키 입력 대기처럼 색을 바꾼 뒤 되돌릴 때 쓴다.
  Vector3 textColor, labelColor;
  bool Bind(WidgetScreen &screen, const std::string &panelName, const std::string &plateName,
            const std::string &textName, const std::string &labelName);
  // 이름을 쓰고 글자 폭에 맞는 판을 골라 칸 폭을 바꾼다. 칸 위치는 그대로다.
  // color가 있으면 글자를 그 색으로 쓴다. 정한 폭을 돌려준다.
  float Set(const std::string &name, const PlateSet &plates, float fade,
            const Vector3 *color = nullptr);
  void Hide();
  // 판 폭 = 글자 폭 + 이만큼. 아트 키캡(S 46, 마우스 79, 누르고 있기 122)에 맞춘 값.
  static constexpr float Padding = 16;
};

// ASCII 밖 글자(한글 등)가 있으면 true. 그런 이름은 한글 글꼴 칸에 쓴다.
bool NeedsWideFont(const std::string &text);
} // namespace BabyDoll::WidgetLogic::MenuParts
