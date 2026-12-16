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
// 상호작용 안내 아트(InGameReview Interaction 9장 + PlayerColors 숨기 키캡). 출처와 원본 대응은
// Game/Content/BabyDoll/UI/WidgetLogic/Hud/SOURCE.md "상호작용 안내" 절. 아트가 바뀌면 여기를 손으로 고친다.
// - PromptGlyph: 키캡 위 키 글자 크기, PromptGlyphFit: 이보다 넓은 키 이름은 줄인다(최소 PromptGlyphMin).
//   키캡 폭의 2/3로 발 차례·초반 안내와 같은 비율이다. 키 글자는 키캡 가운데에 맞춘다.
// - PromptGlyphTop: 키캡 위쪽에서 키 글자 칸 위쪽까지(원본 키 498, 글자 500).
// - PromptHoldArt: 숨기 키캡 그림을 그리는 크기. 그림 128px 중 키캡이 81px이라 키캡이 40px이 된다.
// - PromptTextLift: 글자 덩어리를 키 가운데보다 올리는 양(원본 키 위쪽 498, 글자 위쪽 494, 글자 높이 39).
// - PromptShadow: 글자 그림자 오프셋(원본 +1, +2).
inline constexpr float PromptGlyph = 24, PromptGlyphFit = 27, PromptGlyphMin = 12,
                       PromptGlyphTop = 2, PromptHoldArt = 63, PromptTextLift = 4.5f,
                       PromptShadowX = 1, PromptShadowY = 2;
// 원본 색 값(위젯 파일과 같은 선형 값).
inline const Vector3 PromptLabel{.913099f, .904661f, .854993f},
    PromptLocked{.491021f, .552011f, .552011f}, PromptSub{.624f, .694f, .738f},
    PromptGlyphDark{.006049f, .01096f, .014444f}, PromptShadowColor{.002f, .004f, .004f};
const char *PromptKeyImage();          // 평소 (Key_P1_Active)
const char *PromptKeyPressedImage();   // 누른 순간 (Key_P1_Pressed)
const char *PromptKeyHoldReadyImage(); // 숨기 준비, 점선 원 포함 (Key_P1_HoldReady)
const char *PromptKeyHoldingImage();   // 숨는 중 (Key_P1_Holding)
const char *PromptNearbyDotImage();    // 4 m 안 흰 점 (NearbyDot)
const char *KeyGlyphFont();            // 키 글자 Barlow (한글은 BodyFont)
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
