# HUD 위젯 원본 기록

게임이 읽는 파일은 이 폴더의 위젯 파일이다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

| 우리 파일 | 화면 | 원본 |
|---|---|---|
| `WBP_FootTurn.widget.json` | 발 차례 버튼 (화면 아래 가운데) | `InGameReview/WBP_BD_FootTurn_*` 7장 |
| `WBP_Tutorial.widget.json` | 초반 조작 안내 (발 버튼 위 판) | `InGameReview/WBP_BD_Tutorial_*` 3장 |
| `WBP_RearCam.widget.json` | 후방 CCTV (오른쪽 위, 추격 중) | `CCTV/` 그림 3장만 (위젯 원본 없음) |
| (위젯 파일 없음) | 상호작용 안내 (대상 옆) | `InGameReview/WBP_BD_Interaction_*` 9장 + `Interaction_PlayerColors_20261215` 숨기 키캡 2장 |

## 가져온 곳
| 항목 | 값 |
|---|---|
| 원본 폴더 | `Game/Content/BabyDoll/UI/InGameReview/` |
| 가져온 커밋 | c5acbd9 (원본은 옛 `texture` 표기, 우리 파일은 `sprite` 표기). 키캡 플랫 디자인은 db13b8b(2026-12-16)에서 다시 옮김: 키캡 그림 12장, 키 글자 크기·위치·색 |
| 바뀐 값 보기 | `git diff db13b8b -- Game/Content/BabyDoll/UI/InGameReview Game/Content/BabyDoll/UI/Interaction_PlayerColors_20261215` |
| 그림 | `Textures/` (원본 `InGameReview/Textures/`의 `Key_*` 8장 + `TutorialPanel`·`TutorialKeyP1`·`TutorialKeyP2`·`Mouse` 4장 + `NearbyDot`을 같은 이름으로 복사. 숨기 키캡 2장은 아래 상호작용 절. 마우스 키 그림 `Mouse_Left_Dark`·`_Light`, `Mouse_Right_Dark`·`_Light` 4장은 `KeyMapping_Flat_20261216/Textures/Mouse/`에서 같은 이름으로 복사(db13b8b). 카드키 칸 그림 `CardKey_LV01`은 12-14 시안 `DesignStudies_20261213/Textures/`에서 복사(776c4d6, 코드 HUD `HudStyle::KeycardImage`, 칸 150×150 안 112px. 시안의 칸 판 `Inventory_Slot_124x104`는 UI 기획서 v2 150 칸과 크기가 달라 안 씀). 심박 판 `Heart_Plate_Danger_280x110`·⚠ `Danger_Icon_18x16`도 같은 시안에서 복사(코드 HUD `HeartMonitorHud`, 자리 값은 `HudStyle`의 `Heart*` 상수 = 시안 `WBP_PhotoZone_Threat_Study` 값. 시안의 심전도 그림 `ECG_Danger_130x44`는 박동·색을 못 보여 안 쓰고 같은 자리에 코드로 그림)) |
| 글꼴 | 키 글자: `WidgetLogic/Fonts/BarlowCondensed-SemiBold.ttf` · 이름표·한글 키: 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf` (둘 다 원본 `InGameReview/Fonts/`와 같은 파일) |

## WBP_FootTurn

원본 7장은 칸이 같고 그림·색만 다르다. 우리 파일은 `Blue`(P1 차례)를 바탕으로 칸을 합쳤고, 상태는 코드(`Game/Source/BabyDoll/WidgetLogic/Hud/FootTurnView.cpp`)가 그림·색·알파를 바꿔 만든다.

| 원본 상태 | 뜻 | 코드에서 |
|---|---|---|
| `Blue` / `Pink` | P1 / P2 차례 | 차례인 키 Active, 아닌 키 Idle |
| `Reset` | 어느 발이든 됨 (멈추거나 행동한 뒤) | 두 키 Active. 설정 "발 차례 안내 표시"를 끈 때도 이 모양 (2026-12-16 결정) |
| `Correct` / `CorrectP2` | 맞게 누름 | 누른 키 Pressed 0.1초 + `Key_Correct_Rim` 0.15초 |
| `MistakeP1` / `MistakeP2` | 같은 발 두 번 | 그 키 `Key_Mistake_Rim` 0.26초 + 좌우 흔들림 (키는 Idle 그대로) |

### 이름 대응표 (우리 ← 원본)
`PN`은 P1(왼발) · P2(오른발)이다.

| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `FootTurn` | `WBP_BD_FootTurn_Blue` | |
| `Artboard` | `DesignCanvas` | 화면 가운데 → **아래 가운데**에 붙임(앵커·정렬 0.5, 1). 16:10처럼 세로가 긴 화면에서도 버튼이 바닥에서 뜨지 않게 |
| `PNKeycap` | 같은 이름 | 그림은 코드가 Idle · Active · Pressed로 바꾼다 |
| `PNFeedback` | `Correct`·`Mistake`의 `PNFeedback` | 평소 알파 0. 그림은 코드가 Correct · Mistake 테두리로 바꾼다 |
| `PNGlyph` | `P1Glyph` ("S", 62, 위쪽 890) | 가로 가운데 정렬 + 내용 크기로 바꿈(키 이름이 바뀌어도 가운데). 가운데 x = 키캡 왼쪽 + 48 = 키캡 가운데. 원본 칸 가운데(+52)는 왼쪽 정렬 칸에 여백이 붙은 값이라 글자 가운데가 아니다(2026-12-16 고침, 처음엔 +52로 옮겨 4px 오른쪽으로 치우쳤음) |
| `PNGlyphDot` | `P2Glyph` (".", 102, 위쪽 837) | 마침표는 아트가 크기·높이를 따로 맞춰서 칸을 따로 둠 |
| `PNGlyphWide` | 원본 없음 | 한글·화살표 키 이름(↑ 등)용 Noto 33(Barlow 62와 같은 비율), 칸 위쪽 904.5(Barlow 대문자 가운데에 맞춘 계산값). Barlow에 한글이 없다 |
| `PNGlyphIcon` | 원본 없음 | 마우스 왼쪽·오른쪽 버튼용 그림 칸 64×64, 키캡 가운데(P1 [866, 899], P2 [990, 899]). 키캡 모양 마우스 그림(`KeyMapping_Flat_20261216`, 128px 중 마우스 44px)을 키캡 안 약 86px 중 22px로 그린다. 글자 색이 어두우면 `_Dark`, 밝으면 `_Light` 그림. 평소 알파 0 |
| `PNLabel` | 같은 이름 | 가로 가운데 정렬로 바꿈(혼자 하기 이름표 "왼발 / 오른발"도 가운데). 가운데 x는 키 글자와 같다(키캡 가운데) |

### 코드에 있는 값 (위젯 기본값에 없는 것)
색은 원본 7장의 값(선형)이다.

| 값 | 내용 |
|---|---|
| 키 글자 색 | Active 키 위 어둡게 `0.005182, 0.015209, 0.024158` · Idle·Pressed 키 위 밝게 `0.921582, 0.930111, 0.913099` (db13b8b 값) |
| 이름표 색 | 차례·누름이면 P1 `0.283149, 0.658375, 0.930111` / P2 `0.896269, 0.412543, 0.584078`, 차례 아님·실수면 회색 `0.491021, 0.552011, 0.552011` |
| 깜빡임 · 흔들림 | 맵 공통 수치(GameRulesComponent)로 맵마다 바꾼다. `footPressSeconds` 0.1 (UI 기획서 v2 13장 "0.1초 눌리고") · `footCorrectFlashSeconds` 0.15 (13·31장 CorrectFlashTime, 제안) · `footMistakeFlashSeconds` 0.26 (기획서에 시간이 없어 시안 뷰어 `BabyDoll__UI__.html` 값) · `footMistakeShake` 6px (13장 "좌우로 흔들린다", 폭은 우리가 정함, 0이면 끔). 흔들림은 키캡·테두리·키 글자만 움직이고 이름표는 그대로, 표시 시간 동안 3번 왕복하며 줄어든다 |
| 혼자 하기 이름표 | "왼발" / "오른발" (원본에 없음, 우리가 정함) |
| 키 글자 줄이기 | 이름이 64px(키캡 폭의 2/3)보다 넓으면(Shift, 휠 클릭 등) 64px에 맞게 줄임, 최소 16. 칸 위쪽을 내려 보이는 가운데를 지킴 |

## WBP_Tutorial

원본 3장은 같은 칸에 알파만 다르다: `Start`(안내 1) · `Half`(안내 칸만 0.5) · `Hidden`(안내 칸 없음). 세 장 모두 발 버튼(FootTurn과 같은 좌표)이 같이 그려져 있는데, 발 버튼은 `WBP_FootTurn`이 그리므로 우리 파일에는 **안내 칸만** 옮겼다(2026-12-16, 관리를 위해 발 차례와 위젯을 나눔).
알파·시간은 코드(`Game/Source/BabyDoll/WidgetLogic/Hud/TutorialGuide.cpp`, 화면은 `TutorialView.cpp`)가 정한다.

| 원본 상태 | 코드에서 |
|---|---|
| `Start` | 나타나서 맞게 걸은 걸음이 `tutorialHalfSteps`(기본 4) 전이면 알파 1 |
| `Half` | `tutorialHalfSteps` 이상이면 0.5 |
| `Hidden` | `tutorialHideSteps`(기본 8) 이상이면 0, 그 뒤 화면을 뗀다 |

### 이름 대응표 (우리 ← 원본)
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Tutorial` | `WBP_BD_Tutorial_Start` | |
| `Artboard` | `DesignCanvas` | `WBP_FootTurn`과 같이 **아래 가운데**에 붙임. 좌표는 원본 그대로라 발 버튼과의 간격이 유지된다 |
| `TutorialPlate`, `WalkLeftKey`, `WalkRightKey`, `MouseIcon`, `WalkInstruction`, `LookInstruction` | 같은 이름 | 그대로 |
| `WalkLeftGlyph` / `WalkRightGlyph` | `WalkLeftGlyph` ("S", 19, 위쪽 771) | 가로 가운데 정렬 + 내용 크기. 가운데 x = 작은 키(28px) 왼쪽 + 14 = 작은 키 가운데. 글자색은 원본처럼 두 키 모두 어둡게. 오른쪽 칸은 기본 알파 0 |
| `WalkLeftGlyphDot` / `WalkRightGlyphDot` | `WalkRightGlyph` (".", 28, 위쪽 758) | 마침표 칸. 왼쪽 칸은 기본 알파 0 |
| `WalkLeftGlyphWide` / `WalkRightGlyphWide` | 원본 없음 | 한글·화살표 키 이름용 Noto 10, 칸 위쪽 775.5(Barlow 대문자 가운데에 맞춘 계산값) |
| `WalkLeftGlyphIcon` / `WalkRightGlyphIcon` | 원본 없음 | 마우스 키용 그림 칸 20×20, 작은 키 가운데(왼쪽 [838, 773], 오른쪽 [875, 773]). `_Dark` 그림(글자가 어둡다). 평소 알파 0 |

### 코드·맵 수치에 있는 값
| 값 | 내용 |
|---|---|
| 뜨는 때 | 새 게임 시작 후 `tutorialDelay`초(기본 4.5, 시작 자막 4초 뒤), 조작 잠금이 풀린 뒤. 맵 공통 수치(GameRulesComponent)에서 바꾼다 |
| 사라지는 걸음 | `tutorialHalfSteps` 4 · `tutorialHideSteps` 8 (UI 기획서 v2 31장 TutorialFadeSteps, 제안 값) |
| 알파 바뀌는 시간 | 0.3초 (우리가 정함) |
| 작은 키 글자 줄이기 | 이름이 19px보다 넓으면 줄임, 최소 8 (발 차례 버튼과 같은 비율, 키 폭의 2/3) |
| 안 뜨는 때 | 이어하기·체크포인트 재시작, 지하 도착(층 이동), 혼자 하기 WASD 자유 이동, 개발자 도구 "옛 HUD 화면" |

## 상호작용 안내 (위젯 파일 없음, 코드)

대상을 따라다니고 글자 길이로 폭이 바뀌어서 위젯 파일 없이 기존 코드(`Game/Source/BabyDoll/InteractionPromptUi.cpp`)가 그린다(2026-12-16 결정). 그림 경로·색·크기는 `Game/Source/BabyDoll/HudStyle.h/.cpp`의 `Prompt*` 상수에 있다. 아트가 바뀌면 이 상수를 손으로 고친다.
원본: `InGameReview/WBP_BD_Interaction_*` 9장(배치·글자) + `Interaction_PlayerColors_20261215`(숨기 키캡 2장, A안).

| 원본 상태 | 그림 (이 폴더 `Textures/`) | 원본 그림 |
|---|---|---|
| `Nearby` (4m 안, 사용 범위 밖) | `NearbyDot.png` 14px | `InGameReview/Textures/NearbyDot.png` |
| `CloseDoor`·`Crawl`·`PutDown` (평소) | `Key_P1_Active.png` 40px + 키 글자 어둡게 | 발 차례와 같은 복사본 |
| `*Pressed` (누름) | `Key_P1_Pressed.png` + 키 글자 밝게 | 발 차례와 같은 복사본 |
| PlayerColors `A_Hide_HoldReady` (숨기 준비) | `Key_P1_HoldReady.png` 38px(그림 128px 중 키캡 120px → 평소 키캡과 같은 크기). db13b8b에서 점선 원이 빠져 평소 키캡과 모양이 같다 | `Interaction_PlayerColors_20261215/Textures/Key_P1_Blue_A_HoldReady.png` |
| PlayerColors `A_Hide_Holding` (숨는 중) | `Key_P1_Holding.png` 38px + 키 글자 밝게 + 코드의 도는 점 | `Interaction_PlayerColors_20261215/Textures/Key_P1_Blue_A_Holding_Muted.png` |
| `Locked`·`CardRequired` | 그림 없음, 회색 글자 | |

| 값 | 내용 |
|---|---|
| 키 글자 | Barlow 26(`WidgetLogic/Fonts/BarlowCondensed-SemiBold.ttf`), 한글·화살표 이름은 Noto. 키캡 가운데, 위쪽 = 키캡 위쪽 + 4(원본 `InteractionKey`, 키 498 · 글자 502). 27px(키캡 폭의 2/3)보다 넓으면 줄임, 최소 12 |
| 글자 색 (원본 값) | 행동 이름 `0.913099, 0.904661, 0.854993` · 잠김 회색 `0.491021, 0.552011, 0.552011` · 둘째 줄("누르고 있기") `0.624, 0.694, 0.738`(PlayerColors) · 키 글자 어둡게 `0.005182, 0.015209, 0.024158` / 밝게 `0.921582, 0.930111, 0.913099` · 그림자 검정 (+1, +2) 알파 1 |
| 위치 | 키 40px, 키와 글자 사이 12, 대상에서 오른쪽 40 (원본과 지금 코드가 같음). 글자 덩어리는 키 가운데보다 4.5px 위(원본 키 위쪽 498, 글자 위쪽 494) |
| 누름 | 행동이 실제로 실행된 순간 바로 전에 그린 안내를 붙잡아 눌린 모양으로 `interactPressSeconds`(기본 0.1)초 보인다. 그 시간 동안 `interactPressGrow`(기본 0.18 = 18%)만큼 커졌다 돌아온다(UI 기획서 v2 15장). 커질 때 키 가운데는 제자리(옛 모양은 왼쪽 끝 고정). 잠김·숨기에는 없다 |
| 마우스 키 | 좌클릭·우클릭은 키캡(`Key_P1_Idle` 등) 위에 마우스 그림 27px(`HudStyle::PromptMouseIcon`)을 키 글자 대신 그린다. 그림은 `Mouse_Left/Right_Dark`(평소, 밝은 키캡) / `_Light`(누름·누르고 있기, 어두운 키캡). 휠 클릭은 아트 그림이 없어 지금처럼 `[ 휠 클릭 ]` 글자로 둔다 |
| 옛 모습 | 개발자 도구 "옛 HUD 화면"을 켜면 Kenney 키 그림과 옛 글자색으로 그린다 |

## WBP_RearCam

아트(`CCTV/`, d8abb1d, 2026-12-15)는 그림 3장뿐이라 칸 배치는 우리가 정했다. 그림은 `Textures/`에 같은 이름으로 복사했다. 코드는 `Game/Source/BabyDoll/WidgetLogic/Hud/RearCamView.cpp`.

| 칸 | 그림 · 값 | 출처 |
|---|---|---|
| `Frame` | 520×296, 오른쪽 위에서 48·48 | 위치·크기: 기획서 v5 5.3, UI 기획서 v2(설계 문서 3.9) |
| `Border` | 그림 없는 칸, 빨강 `0.85, 0.10, 0.12` 알파 0.8 (옛 화면 판과 같은 색). 영상보다 4px 크게 깔아 테두리 4px | 테두리 4px: UI 기획서 v2 |
| `Backdrop` | 검정 512×288. 영상이 없을 때(일시정지) 보인다 | 우리가 정함 |
| `Video` | 512×288. 코드가 후방 카메라 영상을 넣고 알파를 켠다 (파일 알파 0) | 찍는 크기 `rearWidth/Height` 512×288과 같음 |
| `Noise` | `CCTV_Screen.png` 1280×720 → 512×288 (0.4배) | 아트 |
| `Title` · `TitleShadow` | "REAR CAM", `BarlowCondensed-SemiBold` 20px, 글자색은 상호작용 안내 행동 이름 색, 그림자 검정 (+1, +1) 알파 0.8 | 글자: 기획서 v5·UI 기획서 v2. 글꼴·크기·위치는 우리가 정함(아트 없음) |
| `RecPlate` · `RecDot` | `CCTV_REC.png` · `CCTV_Recording.png` 180×135 → 72×54 (덮개와 같은 0.4배). 같은 자리에 겹치면 점이 판 왼쪽 빈자리에 들어간다. 오른쪽 위 | 아트. 위치는 우리가 정함 |

| 동작 | 값 |
|---|---|
| 녹화 점 | 1초에 0.6초 켜짐 (`RearCamView::DotOn`, 옛 화면 "● 녹화"와 같음). 판과 "REC" 글자는 그대로 |
| 켜고 끄기 | 그대로: 추격 중 + `rearHold`(5초), 설정 화면 탭 "추격 CCTV 화면"(기본 꺼짐, 4453859), 연출 중 HUD 숨김. 개발자 도구 "CCTV 미리 보기"로 추격 없이 띄울 수 있다(설정이 켜져 있어야 함) |
| 거리 글자 | 없앰 (UI 기획서 v2). 옛 화면에만 있다 |
| 옛 모습 | 개발자 도구 "옛 HUD 화면"을 켜면 옛 판·"후방 카메라 ● 녹화"·거리 글자로 그린다 |
