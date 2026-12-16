#include "HudStyle.h"
#include "GameKeyBindings.h"
namespace BabyDollHudStyle {
const char *BodyFont() {
  return "Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf";
}
const char *TitleFont() {
  return "Game/Content/BabyDoll/UI/ThirdParty/Creepster/Creepster-Regular.ttf";
}
const char *TitleShade() { return "Game/Content/BabyDoll/UI/title_shade.png"; }
const char *SliderTrack() { return "Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/slider_track.png"; }
const char *SliderHandle() { return "Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/slider_handle.png"; }
// 카드키 칸 그림: 12-14 시안 DesignStudies_20261213의 CardKey_LV01을 복사해 쓴다. 옛 HUD 화면은 옛 회색 카드.
const char *KeycardImage(bool legacy) {
  return legacy ? "Game/Content/BabyDoll/UI/keycard.png"
                : "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/CardKey_LV01.png";
}
// 심박 판·⚠ 아이콘: 12-14 시안 DesignStudies_20261213에서 같은 이름으로 복사.
const char *HeartPlateImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Heart_Plate_Danger_280x110.png"; }
const char *HeartDangerImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Danger_Icon_18x16.png"; }
const char *HideVignetteImage() { return "Game/Content/BabyDoll/UI/hide_vignette.png"; }
const char *InteractDotImage() { return "Game/Content/BabyDoll/UI/interact_dot.png"; }
const char *PromptKeyImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Key_P1_Active.png"; }
const char *PromptKeyPressedImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Key_P1_Pressed.png"; }
const char *PromptKeyHoldReadyImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Key_P1_HoldReady.png"; }
const char *PromptKeyHoldingImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Key_P1_Holding.png"; }
const char *PromptNearbyDotImage() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/NearbyDot.png"; }
const char *KeyGlyphFont() { return "Game/Content/BabyDoll/UI/WidgetLogic/Fonts/BarlowCondensed-SemiBold.ttf"; }
#define MOUSE_ICON "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Mouse_"
const char *MouseKeyIcon(const std::string &keyName, bool dark) {
  if (keyName == GameKeyBindings::Name(Key::MouseLeft))
    return dark ? MOUSE_ICON "Left_Dark.png" : MOUSE_ICON "Left_Light.png";
  if (keyName == GameKeyBindings::Name(Key::MouseRight))
    return dark ? MOUSE_ICON "Right_Dark.png" : MOUSE_ICON "Right_Light.png";
  return nullptr;
}
#undef MOUSE_ICON
const char *MouseLookIcon() { return "Game/Content/BabyDoll/UI/WidgetLogic/Hud/Textures/Mouse.png"; }
const char *MouseLookImage() { return "Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/mouse_move.png"; }
const char *MistakeImage(int foot) {
  return foot == 0 ? "Game/Content/BabyDoll/UI/error_left.png"
                   : "Game/Content/BabyDoll/UI/error_right.png";
}
std::string KeyImage(Key key) {
  const char *name = nullptr;
  switch (key) {
  case Key::S:
    name = "keyboard_s";
    break;
  case Key::D:
    name = "keyboard_d";
    break;
  case Key::W:
    name = "keyboard_w";
    break;
  case Key::T:
    name = "keyboard_t";
    break;
  case Key::Period:
    name = "keyboard_period";
    break;
  case Key::Escape:
    name = "keyboard_escape";
    break;
  case Key::Enter:
    name = "keyboard_enter";
    break;
  case Key::MouseRight:
    name = "mouse_right";
    break;
  default:
    return {};
  }
  return std::string("Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/") +
         name + ".png";
}
std::string PanelImage(int r, int c) {
  return "Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_" +
         std::to_string(r) + std::to_string(c) + ".png";
}
} // namespace BabyDollHudStyle
