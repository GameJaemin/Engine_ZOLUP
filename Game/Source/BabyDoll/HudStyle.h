#pragma once
#include "Core/Math/Vector3.h"
#include "Input/Key.h"
#include <string>
namespace BabyDollHudStyle {
inline constexpr float Body = 26, Small = 20, Large = 40, Margin = 48;
inline const Vector3 White{.94f, .95f, .95f}, Gray{.48f, .50f, .52f},
    Red{.85f, .10f, .12f};
// UI 기획서 v2 14장 상호작용 안내 (1080p 기준 px).
inline constexpr float PromptHeight = 56, PromptKey = 40, PromptText = 26,
                       PromptOffset = 40, PromptDot = 14;
// 안전 영역: 좌우·아래 64, 위 48 (5장).
inline constexpr float SafeSide = 64, SafeTop = 48, SafeBottom = 64;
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
// 숨는 책상 아래에서 화면 외곽을 어둡게 하는 그라데이션(흰색+알파, 검정으로 칠해 쓴다).
const char *HideVignetteImage();
const char *InteractDotImage();
} // namespace BabyDollHudStyle
