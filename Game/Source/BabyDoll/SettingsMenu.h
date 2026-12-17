#pragma once
#include "Core/Math/Vector2.h"
#include <array>
#include <optional>
#include <string>
#include <vector>
struct PlayerUi;
// UI 기획서 v2 24장 설정 화면: 탭(조작 · 화면 · 소리 · 게임)과 항목 목록, 값 바꾸기, 화면 배치.
// 설정 화면에서 ui.selected 0은 탭 줄이고, 1부터 지금 탭의 항목이다.
namespace SettingsMenu {
enum class Item {
  KeyMapping,
  Sensitivity,
  InvertY,
  FootHint,
  PlayMode,
  SoloMove,
  Guide,
  ResetDefaults,
  Resolution,
  WindowMode,
  Brightness,
  HeartMonitor,
  HeartVisual,
  HeartSound,
  MistakeFlash,
  RearCam,
  StitchRedLight,
  SmashShake,
  SoundRingOcclusion,
  Volume,
  Assist,
  GodMode,
  PlayerFur,
  StitchFur,
  MusicVolume,
  EffectsVolume,
  MinigameDifficulty
};
inline constexpr int TabCount = 4;
const char *TabName(int tab);
const std::vector<Item> &Items(int tab);
// 설정 화면에서 항목이 놓인 탭과 줄(ui.selected 값)을 찾는다.
int TabOf(Item item);
int RowOf(Item item);
std::optional<Item> Selected(const PlayerUi &ui);
std::string Label(Item item);
// 값 칸 글자. 누르면 다른 화면으로 가는 항목은 "변경 ›"처럼 안내만 쓴다.
std::string Value(const PlayerUi &ui, Item item, bool godMode,
                  const std::string &alternatingFeet);
bool IsSlider(Item item);
float SliderValue(const PlayerUi &ui, Item item);
void SetSlider(PlayerUi &ui, Item item, float t);
// ← → 또는 클릭으로 값 바꾸기. 슬라이더·켜고 끄기·고르기 항목만 바뀐다.
bool Step(PlayerUi &ui, Item item, int sign);
// 창 모드 해상도 메뉴의 목록이다. 0번은 0 × 0(창 크기 유지), 그 뒤는 엔진이 알려 주는
// 모니터 지원 해상도 중 모니터보다 크지 않은 것을 작은 것부터 둔다.
std::vector<std::array<int, 2>> WindowSizes();
// 밝기, 화면 모드와 창 모드 해상도를 엔진 DisplaySettings로 넘긴다. loading은 설정 파일을 처음 읽은 직후다.
// 에디터 Play에서는 엔진이 값만 남기고 에디터 창에는 적용하지 않는다.
void ApplyDisplay(const PlayerUi &ui, bool loading);
// 저장되는 설정을 처음 값으로 되돌린다. 플레이 모드(솔로·협동)와 솔로 이동 방식은 유지한다.
void ResetDefaults(PlayerUi &ui);

// 1920×1080 캔버스 위 배치.
inline constexpr float TabX = 100, TabY = 300, TabStep = 180, TabWidth = 150;
inline constexpr float RowX = 100, RowY = 380, RowStep = 52, RowWidth = 900;
inline constexpr float ValueX = 620, SliderWidth = 280;
int TabAt(Vector2 point);
// 항목 줄(0부터)을 찾는다. 없으면 -1.
int RowAt(Vector2 point, int count);
// 슬라이더 칸 위면 0~1 위치.
std::optional<float> SliderAt(Vector2 point, int row);
} // namespace SettingsMenu
