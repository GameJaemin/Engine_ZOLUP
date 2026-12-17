#pragma once
#include "Core/Math/Transform.h"
#include "Core/Math/Vector2.h"
#include "GameKeyBindings.h"
#include "HudRoot.h"
#include "PlayerGameHud.h"
#include "PlayerModalHud.h"
#include <array>
#include <optional>
#include <string>
struct PlayerUi {
  PlayerUi();
  PlayerGameHud game;
  PlayerModalHud modal;
  // 메뉴는 1920×1080 한 장으로 짰으므로 화면 가운데 아트보드에 놓는다.
  BabyDoll::HudRoot hud{BabyDoll::HudRoot::Layout::Artboard};
  // Level change fade over the whole Game view. Attached after the other
  // roots so it covers them.
  BabyDoll::HudRoot levelFade;
  BabyDoll::HudRoot::Image levelFadeShade;
  BabyDoll::HudRoot::Text levelFadeText;
  // 함정(파쇄기) 사망: 검은 화면 위 '사망' 제목과 설명. deathShade는 되살아난 뒤 걷히는 암전 값이다.
  BabyDoll::HudRoot::Text deathTitle, deathText;
  float deathShade = 0;
  BabyDoll::HudRoot::Image shade;
  BabyDoll::HudRoot::Text title, notice, hint;
  // 메뉴 줄 글자. 설정 화면에서는 rows가 항목 이름, values가 값 칸이다.
  std::array<BabyDoll::HudRoot::Text, 12> rows, values;
  // 설정 탭(조작 · 화면 · 소리 · 게임)과 지금 탭 밑줄, 키 매핑 묶음 제목.
  std::array<BabyDoll::HudRoot::Text, 4> tabs, groups;
  BabyDoll::HudRoot::Image tabLine;
  std::array<BabyDoll::HudRoot::Text, 6> keyLabels;
  std::array<BabyDoll::HudRoot::Image, 6> keys;
  // 한 탭에 슬라이더가 여러 개일 수 있다(소리 탭: 전체 · 배경음 · 효과음).
  std::array<BabyDoll::HudRoot::Image, 4> sliderTracks, sliderHandles;
  int screen = 0, selected = 0, context = -1;
  float volume = 1, sensitivity = .1f;
  // 배경음(음악 버스: 드론 · 추격 음악 · 타이틀)과 그 밖의 효과음 배율. 0~2(200%), 전체 볼륨 아래에서 곱한다.
  float musicVolume = 1, effectsVolume = 1;
  bool disableAssist = false, loaded = false;
  // 미니게임 난이도 쉬움(설정 '게임' 탭). 발전기 3칸·판정 폭 넓게·바늘 느리게, 컨베이어 시간 두 배(MinigameDifficulty). 기본은 보통.
  bool easyMinigame = false;
  bool soloControls = false, soloWasd = false;
  // 화면 오른쪽 아래 심박 표시(숫자 · 심전도). 기본은 켜짐.
  bool heartMonitor = true;
  // 캐릭터 가슴 위에서 뛰는 심장(BodyHeartVisual). 기본은 꺼짐.
  bool heartVisual = false;
  // 박동마다 나는 심장 소리. 기본은 켜짐.
  bool heartSound = true;
  // 발을 틀렸을 때 틀린 발 쪽 화면 절반에 번지는 붉은 효과. 기본은 꺼짐.
  bool mistakeFlash = false;
  // 스티치 추격 중 화면 오른쪽 위 후방 CCTV 화면 표시.
  bool rearCam = false;
  // 플레이어와 스티치의 털(각 Art 프리팹이 덮어쓴 재질). 끄면 모델 원래 재질로 그린다. 기본은 켜짐.
  bool playerFur = true, stitchFur = true;
  // 스티치가 테이블·라디오·오리·문을 내려칠 때의 화면 흔들림. 기본은 켜짐.
  bool smashShake = true;
  // UI 기획서 v2 24장 필수 설정: 마우스 상하 반전, 발 차례 안내 표시.
  bool invertY = false, footHint = true;
  // 벽 뒤 링: 0 점선, 1 흐린 윤곽, 2 점 입자, 3 기본(가려짐).
  int soundRingOcclusion = 0;
  // 기본값으로 되돌리기의 감도. 게임 설정(config)의 처음 감도를 쓴다.
  float defaultSensitivity = .1f;
  // 설정 화면의 지금 탭, 조작 가이드를 설정에서 열었는지, 기본값 확인 대기.
  int settingsTab = 0;
  bool guideFromSettings = false, resetArmed = false;
  std::string settingsMessage;
  // 마우스로 메뉴를 고를 때 커서가 움직였는지 보려고 지난 위치를 둔다.
  std::optional<Vector2> lastCursor;
  GameKeyBindings bindings;
  int captureBinding = -1;
  std::string bindingMessage;
  // 화면 모드. 켜면 테두리 없는 창으로 모니터 전체를 덮고, 끄면 창 모드(아래 해상도)다. 기본은 켜짐.
  // 엔진 DisplaySettings가 게임 실행에서만 창에 적용하고 에디터 창은 바꾸지 않는다.
  bool borderlessWindow = true;
  // 창 모드 해상도(가로, 세로 클라이언트 실제 픽셀). 0 × 0은 창 크기를 바꾸지 않는다.
  // 메뉴는 엔진이 알려 주는 모니터 지원 해상도에서 고른다(SettingsMenu::WindowSizes).
  std::array<int, 2> windowSize{0, 0};
  // 화면 밝기 감마. 1이면 그대로, 클수록 어두운 부분이 밝아진다. 엔진 DisplaySettings::SetDisplayGamma로 넘긴다.
  float brightness = 1;
  // 수직 동기화. 엔진 DisplaySettings::SetVSyncEnabled로 넘기며 게임 실행에서만 적용된다. 기본은 꺼짐.
  bool vsync = false;
  // 예전 설정 파일의 "resolution" 번호가 가리키던 크기다. 읽을 때만 쓴다.
  static constexpr std::array<std::array<int, 2>, 5> LegacyResolutions{
      {{0, 0}, {1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}}};
  std::string settingsPath = "Game/Saved/BabyDoll/Settings.json";
  float transition = 0, transitionDuration = 1.8f;
  Transform transitionFrom;
  float fromFov = 80;
  void Load();
  bool Save() const;
};
