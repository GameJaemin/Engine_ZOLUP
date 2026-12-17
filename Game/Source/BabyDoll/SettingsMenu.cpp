#include "SettingsMenu.h"
#include "DisplaySettings.h"
#include "PlayerUi.h"
#include <algorithm>
#include <array>
#include <optional>
#include <cmath>
#include <cstdio>
namespace SettingsMenu {
namespace {
const char *OnOff(bool value) { return value ? "켜짐" : "꺼짐"; }
// 밝기 슬라이더 범위는 엔진이 받는 감마 범위다.
constexpr float MinBrightness = DisplaySettings::MinDisplayGamma;
constexpr float MaxBrightness = DisplaySettings::MaxDisplayGamma;
} // namespace
const char *TabName(int tab) {
  constexpr const char *names[] = {"조작", "화면", "소리", "게임"};
  return tab >= 0 && tab < TabCount ? names[tab] : "";
}
const std::vector<Item> &Items(int tab) {
  // 조작 탭의 앞 네 개와 조작 가이드 · 기본값은 기획서 필수 6개다.
  static const std::array<std::vector<Item>, TabCount> tabs{
      std::vector<Item>{Item::KeyMapping, Item::Sensitivity, Item::InvertY,
                        Item::FootHint, Item::PlayMode, Item::SoloMove,
                        Item::Guide, Item::ResetDefaults},
      // 화면 모드와 창 모드 해상도. 에디터 Play에서도 보이고 값도 저장되지만 엔진이 에디터 창에는 적용하지 않는다.
      std::vector<Item>{Item::WindowMode, Item::Resolution, Item::Brightness, Item::HeartMonitor, Item::HeartVisual,
                        Item::MistakeFlash, Item::RearCam, Item::StitchRedLight,
                        Item::SmashShake, Item::SoundRingOcclusion},
      std::vector<Item>{Item::Volume, Item::MusicVolume, Item::EffectsVolume, Item::HeartSound},
      std::vector<Item>{Item::MinigameDifficulty, Item::Assist, Item::GodMode, Item::PlayerFur, Item::StitchFur}};
  return tabs[std::clamp(tab, 0, TabCount - 1)];
}
int TabOf(Item item) {
  for (int tab = 0; tab < TabCount; ++tab)
    if (std::ranges::find(Items(tab), item) != Items(tab).end())
      return tab;
  return 0;
}
int RowOf(Item item) {
  const auto &items = Items(TabOf(item));
  return int(std::ranges::find(items, item) - items.begin()) + 1;
}
std::optional<Item> Selected(const PlayerUi &ui) {
  const auto &items = Items(ui.settingsTab);
  if (ui.selected < 1 || ui.selected > int(items.size()))
    return std::nullopt;
  return items[ui.selected - 1];
}
std::string Label(Item item) {
  switch (item) {
  case Item::KeyMapping: return "키 매핑";
  case Item::Sensitivity: return "마우스 감도";
  case Item::InvertY: return "마우스 상하 반전";
  case Item::FootHint: return "발 차례 안내 표시";
  case Item::PlayMode: return "플레이 모드";
  case Item::SoloMove: return "솔로 이동";
  case Item::Guide: return "조작 가이드 다시 보기";
  case Item::ResetDefaults: return "기본값으로 되돌리기";
  case Item::Resolution: return "해상도";
  case Item::WindowMode: return "화면 모드";
  case Item::Brightness: return "밝기";
  case Item::HeartMonitor: return "심박 표시";
  case Item::HeartVisual: return "심장 시각 효과";
  case Item::HeartSound: return "심장 소리";
  case Item::MistakeFlash: return "발 실수 붉은 화면";
  case Item::RearCam: return "추격 CCTV 화면";
  case Item::StitchRedLight: return "스티치 빨간 불";
  case Item::PlayerFur: return "플레이어 털";
  case Item::StitchFur: return "스티치 털";
  case Item::SmashShake: return "내려치기 화면 흔들림";
  case Item::SoundRingOcclusion: return "벽 뒤 사운드링";
  case Item::Volume: return "전체 볼륨";
  case Item::MusicVolume: return "배경음 볼륨";
  case Item::EffectsVolume: return "효과음 볼륨";
  case Item::MinigameDifficulty: return "미니게임 난이도";
  case Item::Assist: return "시연용 도움 기능";
  case Item::GodMode: return "무적 모드 (개발자)";
  }
  return "";
}
std::string Value(const PlayerUi &ui, Item item, bool godMode,
                  const std::string &alternatingFeet) {
  char text[64];
  switch (item) {
  case Item::KeyMapping: return "변경 ›";
  case Item::Guide: return "보기 ›";
  case Item::ResetDefaults: return "";
  case Item::Sensitivity:
    std::snprintf(text, sizeof(text), "%.2f", ui.sensitivity);
    return text;
  case Item::Volume:
    std::snprintf(text, sizeof(text), "%d%%", int(ui.volume * 100 + .5f));
    return text;
  case Item::MusicVolume:
  case Item::EffectsVolume:
    std::snprintf(text, sizeof(text), "%d%%",
                  int((item == Item::MusicVolume ? ui.musicVolume : ui.effectsVolume) * 100 + .5f));
    return text;
  case Item::Brightness:
    std::snprintf(text, sizeof(text), "%d%%", int(ui.brightness * 100 + .5f));
    return text;
  case Item::InvertY: return OnOff(ui.invertY);
  case Item::FootHint: return OnOff(ui.footHint);
  case Item::PlayMode: return ui.soloControls ? "솔로" : "협동";
  case Item::SoloMove:
    return ui.soloWasd ? "방향 이동" : alternatingFeet + " 교대";
  case Item::Resolution:
    return ui.windowSize[0] <= 0 ? "창 크기 유지"
                                 : std::to_string(ui.windowSize[0]) + " × " +
                                       std::to_string(ui.windowSize[1]);
  case Item::WindowMode:
    return ui.borderlessWindow ? "테두리 없는 창 (화면 해상도)" : "창 모드";
  case Item::HeartMonitor: return OnOff(ui.heartMonitor);
  case Item::HeartVisual: return OnOff(ui.heartVisual);
  case Item::HeartSound: return OnOff(ui.heartSound);
  case Item::MistakeFlash: return OnOff(ui.mistakeFlash);
  case Item::RearCam: return OnOff(ui.rearCam);
  case Item::StitchRedLight: return OnOff(ui.stitchRedLight);
  case Item::PlayerFur: return OnOff(ui.playerFur);
  case Item::StitchFur: return OnOff(ui.stitchFur);
  case Item::SmashShake: return OnOff(ui.smashShake);
  case Item::SoundRingOcclusion: {
    constexpr const char *styles[] = {"점선", "흐린 윤곽", "점 입자", "기본 (벽 뒤 숨김)"};
    return styles[std::clamp(ui.soundRingOcclusion, 0, 3)];
  }
  case Item::MinigameDifficulty: return ui.easyMinigame ? "쉬움" : "보통";
  case Item::Assist: return OnOff(!ui.disableAssist);
  case Item::GodMode: return OnOff(godMode);
  }
  return "";
}
bool IsSlider(Item item) {
  return item == Item::Sensitivity || item == Item::Volume ||
         item == Item::MusicVolume || item == Item::EffectsVolume ||
         item == Item::Brightness;
}
float SliderValue(const PlayerUi &ui, Item item) {
  // 배경음 · 효과음은 0~200%라 슬라이더 가운데가 100%다.
  if (item == Item::MusicVolume) return ui.musicVolume / 2;
  if (item == Item::EffectsVolume) return ui.effectsVolume / 2;
  if (item == Item::Brightness)
    return (ui.brightness - MinBrightness) / (MaxBrightness - MinBrightness);
  return item == Item::Volume ? ui.volume : (ui.sensitivity - .01f) / .99f;
}
void SetSlider(PlayerUi &ui, Item item, float t) {
  t = std::clamp(t, 0.f, 1.f);
  if (item == Item::Volume)
    ui.volume = std::round(t * 20) / 20;
  else if (item == Item::MusicVolume)
    ui.musicVolume = std::round(t * 40) / 20;
  else if (item == Item::EffectsVolume)
    ui.effectsVolume = std::round(t * 40) / 20;
  else if (item == Item::Brightness)
    ui.brightness = std::clamp(
        std::round((MinBrightness + t * (MaxBrightness - MinBrightness)) * 20) / 20,
        MinBrightness, MaxBrightness);
  else if (item == Item::Sensitivity)
    ui.sensitivity = std::clamp(std::round((.01f + t * .99f) * 100) / 100,
                                .01f, 1.f);
}
bool Step(PlayerUi &ui, Item item, int sign) {
  switch (item) {
  case Item::Sensitivity:
    ui.sensitivity = std::clamp(ui.sensitivity + sign * .01f, .01f, 1.f);
    return true;
  case Item::Volume:
    ui.volume = std::clamp(ui.volume + sign * .05f, 0.f, 1.f);
    return true;
  case Item::MusicVolume:
    ui.musicVolume = std::clamp(std::round((ui.musicVolume + sign * .05f) * 20) / 20, 0.f, 2.f);
    return true;
  case Item::EffectsVolume:
    ui.effectsVolume = std::clamp(std::round((ui.effectsVolume + sign * .05f) * 20) / 20, 0.f, 2.f);
    return true;
  case Item::Brightness:
    // 0.05 칸에 맞춰 더해 반복해도 오차가 쌓이지 않게 한다.
    ui.brightness = std::clamp(std::round((ui.brightness + sign * .05f) * 20) / 20,
                               MinBrightness, MaxBrightness);
    return true;
  case Item::InvertY: ui.invertY = !ui.invertY; return true;
  case Item::FootHint: ui.footHint = !ui.footHint; return true;
  case Item::PlayMode: ui.soloControls = !ui.soloControls; return true;
  case Item::SoloMove: ui.soloWasd = !ui.soloWasd; return true;
  case Item::WindowMode: ui.borderlessWindow = !ui.borderlessWindow; return true;
  case Item::HeartMonitor: ui.heartMonitor = !ui.heartMonitor; return true;
  case Item::HeartVisual: ui.heartVisual = !ui.heartVisual; return true;
  case Item::HeartSound: ui.heartSound = !ui.heartSound; return true;
  case Item::MistakeFlash: ui.mistakeFlash = !ui.mistakeFlash; return true;
  case Item::RearCam: ui.rearCam = !ui.rearCam; return true;
  case Item::StitchRedLight: ui.stitchRedLight = !ui.stitchRedLight; return true;
  case Item::PlayerFur: ui.playerFur = !ui.playerFur; return true;
  case Item::StitchFur: ui.stitchFur = !ui.stitchFur; return true;
  case Item::SmashShake: ui.smashShake = !ui.smashShake; return true;
  case Item::SoundRingOcclusion:
    ui.soundRingOcclusion = (ui.soundRingOcclusion + (sign < 0 ? 3 : 1)) % 4;
    return true;
  case Item::MinigameDifficulty: ui.easyMinigame = !ui.easyMinigame; return true;
  case Item::Assist: ui.disableAssist = !ui.disableAssist; return true;
  case Item::Resolution: {
    const auto sizes = WindowSizes();
    if (sizes.size() < 2)
      return false;
    // 지금 값의 자리에서 한 칸 옮긴다. 목록에 없는 값(다른 모니터에서 고른 크기)이면
    // 크기 순서로 그 사이 자리에서 시작한다.
    const auto at = std::lower_bound(sizes.begin(), sizes.end(), ui.windowSize);
    const int count = int(sizes.size());
    int index = int(at - sizes.begin());
    if (at == sizes.end() || *at != ui.windowSize)
      index -= sign < 0 ? 0 : 1;
    ui.windowSize = sizes[((index + (sign < 0 ? -1 : 1)) % count + count) % count];
    return true;
  }
  default: return false;
  }
}
std::vector<std::array<int, 2>> WindowSizes() {
  std::vector<std::array<int, 2>> sizes{{0, 0}};
  const auto *display = DisplaySettings::Get();
  int maxWidth = 0, maxHeight = 0;
  std::vector<ScreenResolution> supported;
  if (!display || !display->GetMaxWindowedResolution(maxWidth, maxHeight) ||
      !display->GetSupportedResolutions(supported))
    return sizes;
  // 엔진 목록은 작은 것부터 정렬되어 있다. 창 모드로 쓸 수 없는 모니터보다 큰 크기만 뺀다.
  for (const auto &r : supported)
    if (r.width <= maxWidth && r.height <= maxHeight)
      sizes.push_back({r.width, r.height});
  return sizes;
}
void ApplyDisplay(const PlayerUi &ui, bool loading) {
  auto *display = DisplaySettings::Get();
  if (!display)
    return;
  // 범위는 읽기와 메뉴에서 맞춰 두므로 거절되지 않는다.
  display->SetDisplayGamma(ui.brightness);
  // 해상도를 먼저 넘겨 창 모드로 바뀔 때 바로 그 크기가 된다.
  display->SetWindowedResolution(ui.windowSize[0], ui.windowSize[1]);
  // 화면 모드는 고른 값이 바뀔 때만 창에 적용해 F11 전환을 설정 저장마다 되돌리지 않는다.
  // 처음 읽을 때는 창 모드 저장값만 적용한다. 게임은 이미 테두리 없는 창으로 시작하고,
  // --windowed로 연 창은 그대로 둔다.
  static std::optional<bool> applied;
  if (loading ? !applied && !ui.borderlessWindow
              : applied != ui.borderlessWindow)
    display->SetWindowMode(ui.borderlessWindow ? WindowMode::WindowedFullscreen
                                               : WindowMode::Windowed);
  applied = ui.borderlessWindow;
}
void ResetDefaults(PlayerUi &ui) {
  const PlayerUi defaults;
  ui.bindings = {};
  ui.sensitivity = ui.defaultSensitivity;
  ui.invertY = defaults.invertY;
  ui.footHint = defaults.footHint;
  ui.volume = defaults.volume;
  ui.musicVolume = defaults.musicVolume;
  ui.effectsVolume = defaults.effectsVolume;
  ui.windowSize = defaults.windowSize;
  ui.borderlessWindow = defaults.borderlessWindow;
  ui.brightness = defaults.brightness;
  ui.heartMonitor = defaults.heartMonitor;
  ui.heartVisual = defaults.heartVisual;
  ui.heartSound = defaults.heartSound;
  ui.mistakeFlash = defaults.mistakeFlash;
  ui.rearCam = defaults.rearCam;
  ui.stitchRedLight = defaults.stitchRedLight;
  ui.playerFur = defaults.playerFur;
  ui.stitchFur = defaults.stitchFur;
  ui.smashShake = defaults.smashShake;
  ui.soundRingOcclusion = defaults.soundRingOcclusion;
  ui.disableAssist = defaults.disableAssist;
  ui.easyMinigame = defaults.easyMinigame;
}
int TabAt(Vector2 p) {
  for (int tab = 0; tab < TabCount; ++tab) {
    const float x = TabX + tab * TabStep;
    if (p.x >= x - 12 && p.x < x + TabWidth && p.y >= TabY - 10 &&
        p.y < TabY + 52)
      return tab;
  }
  return -1;
}
int RowAt(Vector2 p, int count) {
  if (p.x < RowX - 20 || p.x > RowX + RowWidth || p.y < RowY - 8)
    return -1;
  const int row = int((p.y - (RowY - 8)) / RowStep);
  return row < count ? row : -1;
}
std::optional<float> SliderAt(Vector2 p, int row) {
  const float y = RowY + row * RowStep + 16;
  if (p.x < ValueX - 12 || p.x > ValueX + SliderWidth + 12 || p.y < y - 16 ||
      p.y > y + 24)
    return std::nullopt;
  return std::clamp((p.x - ValueX) / SliderWidth, 0.f, 1.f);
}
} // namespace SettingsMenu
