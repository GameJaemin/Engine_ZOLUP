#pragma once
#include "../../GameKeyBindings.h"
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace BabyDoll::WidgetLogic {
// 메뉴 위젯 한 장 = 화면 하나. 파일은 Game/Content/BabyDoll/UI/WidgetLogic/Menu/.
enum class MenuPage { None, Title, Esc, Clear, Settings, KeyMapping, Guide };

// 설정 화면의 줄 하나. 값 글자는 규칙(SettingsMenu)이 만든 그대로다.
struct SettingsRowFrame {
  enum class Kind {
    Choice, // 값 칸 + 화살표 (켜고 끄기, 고르기)
    Link,   // 값 칸 + 화살표, 누르면 다른 화면 (키 매핑, 조작 가이드)
    Slider, // 슬라이더 + 숫자
    Reset   // 값 칸 가운데 글자, 화살표 없음 (기본값으로 되돌리기)
  };
  Kind kind = Kind::Choice;
  std::string label, value;
  float slider = 0; // Slider일 때 0~1
  bool accent = false;  // "켜짐"처럼 강조색으로 쓸 값
  bool warning = false; // 되돌리기 확인 대기
};

// 조작 가이드 한 줄: 키캡 1~4개와 설명.
struct GuideLineFrame {
  std::vector<std::string> keys;
  std::string text;
};

// 아래 키 줄(시작 메뉴). 키캡에 키 이름(GameKeyBindings::Name)을 쓴다. icon이 있으면 이름 대신 그 그림
// (마우스로 둘러보기). 마우스 왼쪽·오른쪽 버튼은 이름만 줘도 마우스 그림으로 보인다.
struct ControlKeyFrame {
  std::string name;
  const char *icon = nullptr;
  bool down = false;
};

// 이번 프레임에 띄울 메뉴 화면과 그 값. 메인(BabyDollApplication::
// UpdateMenuScreens)이 채우고, 화면 연결(…View)은 이 값만 본다.
struct MenuFrame {
  MenuPage page = MenuPage::None;
  // 화면 전체 투명도. 시작 메뉴에서 게임으로 넘어갈 때 줄어든다.
  float fade = 1;
  // 화면 아래 조작 안내.
  std::string hint;
  // 알림 한 줄(Title·Esc·Clear의 Notice, 설정·키 매핑의 Message).
  // nullopt면 위젯 파일 글자 그대로, 빈 글자면 숨긴다.
  std::optional<std::string> notice;

  // Title · Esc · Clear: 메뉴 줄과 고른 줄(-1은 없음).
  std::vector<std::string> rows;
  int selected = -1;
  // Title: 아래 키 아이콘 6개.
  std::array<ControlKeyFrame, 6> controlKeys;

  // Settings
  int tab = 0;
  bool tabFocused = false; // 탭 줄을 고른 상태
  std::vector<SettingsRowFrame> settingsRows;
  int settingsSelected = -1;

  // KeyMapping: 동작마다 지금 키 이름. 고른 동작(GameKeyBindings::Count는
  // 초기화 버튼, -1은 없음)과 키 입력을 기다리는 동작(-1은 없음).
  std::array<std::string, GameKeyBindings::Count> keyNames;
  int keySelected = -1, keyCapturing = -1;

  // Guide
  std::array<GuideLineFrame, 5> guideLines;
};
} // namespace BabyDoll::WidgetLogic
