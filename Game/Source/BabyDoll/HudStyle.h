#pragma once
#include "Core/Math/Vector3.h"
#include "Input/Key.h"
#include <string>
namespace BabyDollHudStyle {
inline constexpr float Body = 26, Small = 20, Large = 40, Margin = 48;
inline const Vector3 White{.94f, .95f, .95f}, Gray{.48f, .50f, .52f},
    Red{.85f, .10f, .12f};
inline const Vector3 P1{.30f, .83f, .92f}, P2{.95f, .40f, .63f},
    Common{.45f, .85f, .58f};
const char *BodyFont();
const char *TitleFont();
std::string KeyImage(Key key);
const char *MouseLookImage();
std::string PanelImage(int row, int column);
const char *TitleShade();
const char *SliderTrack();
const char *SliderHandle();
const char *MistakeImage(int foot);
const char *KeycardImage();
} // namespace BabyDollHudStyle
