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
// - PromptGlyphTop: 키캡 위쪽에서 키 글자 칸 위쪽까지(원본 키 498, 글자 502).
// - PromptHoldArt: 숨기 키캡 그림을 그리는 크기. 그림 128px 중 키캡이 120px이라, 평소 키캡(192px 중 172px을
//   40px로)과 같은 크기가 되게 38로 그린다.
// - PromptTextLift: 글자 덩어리를 키 가운데보다 올리는 양(원본 키 위쪽 498, 글자 위쪽 494, 글자 높이 39).
// - PromptShadow: 글자 그림자 오프셋(원본 +1, +2).
// - PromptMouseIcon: 마우스 버튼 그림 크기. 아트 마우스 키(KeyMapping_Flat)는 보이는 키캡 59px에 그림 44px이라
//   보이는 키캡 36px에 같은 비율로 27이다.
inline constexpr float PromptGlyph = 26, PromptGlyphFit = 27, PromptGlyphMin = 12,
                       PromptGlyphTop = 4, PromptHoldArt = 38, PromptTextLift = 4.5f,
                       PromptShadowX = 1, PromptShadowY = 2, PromptMouseIcon = 27;
// 원본 색 값(위젯 파일과 같은 선형 값).
inline const Vector3 PromptLabel{.913099f, .904661f, .854993f},
    PromptLocked{.491021f, .552011f, .552011f}, PromptSub{.624f, .694f, .738f},
    PromptGlyphDark{.005182f, .015209f, .024158f}, PromptGlyphLight{.921582f, .930111f, .913099f},
    PromptShadowColor{.002f, .004f, .004f};
const char *PromptKeyImage();          // 평소 (Key_P1_Active)
const char *PromptKeyPressedImage();   // 누른 순간 (Key_P1_Pressed)
const char *PromptKeyHoldReadyImage(); // 숨기 준비 (Key_P1_HoldReady)
const char *PromptKeyHoldingImage();   // 숨는 중 (Key_P1_Holding)
const char *PromptNearbyDotImage();    // 4 m 안 흰 점 (NearbyDot)
const char *KeyGlyphFont();            // 키 글자 Barlow (한글은 BodyFont)
// 키캡 위에 글자 대신 얹는 마우스 그림(아트 KeyMapping_Flat_20261216, 왼쪽·오른쪽 버튼만 있다).
// keyName이 그 버튼 이름(GameKeyBindings::Name)이면 그림 경로, 아니면 nullptr.
// dark: 밝은 키캡 위에 쓰는 어두운 그림. 아니면 밝은 그림(어두운 판 위, 글자 색을 곱해 쓰기도 한다).
const char *MouseKeyIcon(const std::string &keyName, bool dark);
// 시작 메뉴 조작 안내의 "마우스로 둘러보기" 그림(초반 안내의 마우스 그림과 같은 파일).
const char *MouseLookIcon();
// 라디오 자막 아트(UI/Radio_Ring_Light_20261215 WBP_Radio_01~03 견본). 아트가 바뀌면 여기를 손으로 고친다.
// - RadioNearSize / RadioFarSize: RadioNear / RadioFar(cm)에서의 글자 크기. 사이는 선형이다
//   (견본 2 m 32px, 6 m 25px, 10 m 18px이 한 직선). 더 가깝거나 멀면 끝값.
// - RadioWrapWidth: RadioNearSize 기준 줄바꿈 폭(견본 위젯 폭 460).
// - RadioLineSpacing: 줄 간격 = 글자 크기 × 이 값(견본 43/32, 34/25, 24/18).
// - RadioStroke: 외곽선 두께(px). 크기가 바뀌어도 같다.
// - RadioLift: 라디오 위 자막 기준점 높이(cm), RadioHeldLift: 들고 있을 때 플레이어 발 위 높이.
inline constexpr float RadioNearSize = 32, RadioFarSize = 18, RadioNear = 200,
                       RadioFar = 1000, RadioWrapWidth = 460, RadioLineSpacing = 1.34f,
                       RadioStroke = 2, RadioLift = 60, RadioHeldLift = 150;
inline const Vector3 RadioTextColor{1, 1, 1}, RadioStrokeColor{0, 0, 0};
// 심박 표시 아트(UI/DesignStudies_20261213 WBP_PhotoZone_Threat_Study 시안, 위험 상태 한 장).
// 판 왼쪽 위 기준 위치(px). 아트가 바뀌면 여기를 손으로 고친다.
// - HeartNumber*: BPM 숫자(Barlow 54) 왼쪽 위, HeartUnit*: "BPM"(Barlow 22) 왼쪽 위.
// - HeartDanger*: ⚠ 아이콘 왼쪽 위와 크기. heartAudible(주황 기준 BPM)을 넘으면 보인다(시안에 기준 없음).
// - HeartWave*: 심전도 칸 왼쪽 위·크기. 시안은 그림 한 장이지만 박동·색을 보이려고 코드로 그린다.
//   HeartWaveBaseline: 칸 위에서 바탕선까지, HeartWaveAmplitude: 솟음(+1) 높이, HeartWaveOutline: 검은 테두리 두께.
inline constexpr float HeartNumberX = 16, HeartNumberY = 15, HeartNumberSize = 54,
                       HeartUnitX = 16, HeartUnitY = 66, HeartUnitSize = 22,
                       HeartDangerX = 61, HeartDangerY = 69, HeartDangerW = 18, HeartDangerH = 16,
                       HeartWaveX = 134, HeartWaveY = 31, HeartWaveW = 130, HeartWaveH = 44,
                       HeartWaveBaseline = 22, HeartWaveAmplitude = 16, HeartWaveStroke = 2,
                       HeartWaveOutline = 1;
inline const Vector3 HeartUnitColor{0.814847f, 0.775822f, 0.679542f}, HeartOutlineColor{0, 0, 0};
const char *HeartPlateImage();
const char *HeartDangerImage();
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
// 카드키 칸 그림. legacy면 개발자 도구 '옛 HUD 화면'용 옛 그림.
const char *KeycardImage(bool legacy = false);
// 숨는 책상 아래에서 화면 외곽을 어둡게 하는 그라데이션(흰색+알파, 검정으로 칠해 쓴다).
const char *HideVignetteImage();
const char *InteractDotImage();
} // namespace BabyDollHudStyle
