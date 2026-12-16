# 컨베이어 제어판 위젯 원본 기록

게임이 읽는 파일은 이 폴더의 `WBP_Conveyor.widget.json` 하나다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

## 가져온 곳
| 항목 | 원본 |
|---|---|
| 메인 화면 | `Game/Content/BabyDoll/UI/Conveyor_Clean_20261215/WBP_CV_Main.widget.json` |
| 경고등 | `Game/Content/BabyDoll/UI/Conveyor_Clean_20261215/WarningLights/WBP_CV_Alarm_00_Ready.widget.json` |
| 가져온 커밋 | 8ab1521, 2bb7988 (스프라이트 표기 전환 48c3658 반영본) |
| 새 아트 (12-16) | `Game/Content/BabyDoll/UI/Minigames_Art_20261216/Conveyor/WBP_MG_CV_Main.widget.json`, 취소 버튼 `.../Shared/WBP_MG_Cancel.widget.json` |
| 새 아트 커밋 | 3720fc9, 181f5e2 |

바뀐 값 보기: `git diff 48c3658 -- Game/Content/BabyDoll/UI/Conveyor_Clean_20261215`,
`git log -- Game/Content/BabyDoll/UI/Minigames_Art_20261216`

12-16 새 아트에서 바뀐 것: 왼쪽 판이 숫자 없는 무지 판(`T_CV_L_Idle/Correct/Wrong.png`),
오른쪽 키가 플랫 키캡(`Minigame/Shared/Textures/Key_P1·P2_Default.png`) + IBM Plex 글자,
"Esc 닫기" 그림이 공용 취소 버튼. 배경·배선·LED·경고등은 바이트까지 같아 그대로다.

## 이름 대응표 (우리 ← 원본)
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Conveyor` | `WBP_CV_Main` | |
| `Artboard` | `Panel_1920x1080` | |
| `Background`, `Wires` | 같은 이름 | |
| `TimerUnlit`, `Timer` | `Timer_Unlit`, `Timer` | |
| `InputN` (N=1~5) | `Input_0N` (Button) | 패널로 바꿈. 이 화면은 발 키로만 받으므로 마우스 클릭을 가져가지 않게 했다 |
| `InputN_Plate` | `Input_0N`의 sprite | 버튼 그림을 이미지 칸으로 뺐다. 새 아트에는 번호 글자가 없다 |
| `LampN` | `LED_0N` | |
| `OutputN` | `Output_0N` (Button) | 패널로 바꿈 |
| `OutputN_Plate` | `Output_0N`의 sprite | |
| `OutputN_Key` | `Key_0N` (글자 S, IBM Plex 52.5) | 가로 가운데·위쪽 기준 칸으로 바꿈(키 이름이 S가 아니어도 판 가운데에 오게). 아래 "키 글자 칸" |
| `OutputN_KeyDot` | `Key_03` (마침표, IBM Plex 101.25) | 마침표용 칸을 줄마다 따로 둠 |
| `OutputN_KeyWide` | (새로 만듦) | 한글·화살표 키 이름(Noto 28). IBM Plex에 한글이 없다 |
| `OutputN_KeyIcon` | (새로 만듦) | 마우스 왼쪽·오른쪽 그림 55×55, 판 가운데. 아트 마우스 키캡(키 64 중 그림 44)과 같은 비율 |
| `Alarm1~3` | `WarningLight_01~03` (경고등 위젯) | |
| `Close` | `Close` (Button, `Shared/WBP_MG_Cancel`) | 패널로 바꿈. 아래 "취소 버튼" |
| `Close_Plate` | `Close`의 sprite (`Cancel_Plate.png`) | 패널을 채우는 그림 칸 |
| `Close_Esc`, `Close_Caption` | `Cancel_Esc`, `Cancel_Caption` | 같은 값(가운데 정렬, 내용 크기) |

### 키 글자 칸
네 칸(`OutputN_Key`, `…Dot`, `…Wide`, `…Icon`)은 HUD 키캡과 같은 규칙(`WidgetLogic/Hud/KeyGlyph`)으로 하나만 켠다.
아트 칸은 가운데 정렬 상자(`anchor·alignment 0.5`)인데, 글자를 줄일 때 위쪽을 맞추는 규칙에 맞춰
가로 가운데·위쪽 기준(`alignment 0.5, 0`)으로 옮겼다. 엔진 줄 높이 = 1.3 × 글자 크기(IBM Plex).
- S: 아트 상자 가운데 y 37.5 → 위 37.5 − 0.65 × 52.5 = 3.375
- 마침표: 아트 상자 가운데 y 5.62 → 위 5.62 − 0.65 × 101.25 = −60.19
- 한글(Noto 28 = 52.5 × 33/62, 발 차례 키캡과 같은 비율): 보이는 가운데를 S와 같은 38.9에 → 위 17
- 키 이름이 64보다 넓으면 16까지 줄인다(`ConveyorView.cpp`의 `MaxGlyphWidth`)

### 취소 버튼
엔진 Button은 비활성이어도 마우스 왼쪽 클릭을 가져가므로 패널 + 그림으로 두고, 누른 자리는
코드가 판정한다(`WidgetLogic/Minigame/CancelButton`). 왼쪽 클릭은 Esc와 같다. 마우스가 위에 있으면
`Close_Plate` 색을 4배, 누르고 있으면 0.68배로 한다. 0.68은 아트 버튼의 pressedColor다. 엔진은 sRGB 그림을
선형 색에서 곱해서 어두운 판은 아트 hoveredColor 1.3으로는 차이가 작다(판 몸통 sRGB 23,33,46 → 1.3배 27,38,52,
4배 52,70,93). 판정에 쓰는 마우스는 같은 프레임의 두 번째 호출(`DrawScenario`, 빈 입력)에서 앞 값을 쓴다.

## 우리가 넣은 안내 글자 (원본 없음)
문구는 UI 기획서 v2 28장을 따른다. 아트가 정식 글꼴·문구를 주면 이 칸들을 바꾼다.
글꼴은 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf`. 색은 아트 시안 `Interaction_PlayerColors_20261215`의 값이다. 발전기와 같은 스타일이다.

| 칸 | 문구 | 크기 · 색 |
|---|---|---|
| `Title` | 컨베이어 제어판 | 28 · 본문색 |
| `BoardLabel` | 자르는 판 | 21 · 안내색 |
| `LightLabel` | 끝 불 | 21 · 안내색 |
| `LegendP1` | 파랑이면 P1 [{key}] | 22 · P1 색 |
| `LegendP2` | 핑크면 P2 [{key}] | 22 · P2 색 |
| `MissLabel` | 실수 | 21 · 안내색 (경고등 받침대 왼쪽 끝) |

## 코드가 바꾸는 것 (`Game/Source/BabyDoll/WidgetLogic/Minigame/ConveyorView.cpp`)
- `Wires`: 프리셋 번호에 맞는 `Textures/Wires/T_CV_Wiring0N.png`
- `InputN_Plate`: `T_CV_L_Idle/Correct/Wrong.png`
- `LampN`, `OutputN_Plate`: 불 색(파랑/핑크)에 맞는 그림(`T_CV_LED_*`, `Shared/Textures/Key_P1·P2_Default.png`)
- `OutputN_Key…`: 불 색에 맞는 발 키 이름. 영문·마침표·한글·마우스 그림 중 맞는 칸만 켠다
- `Close_Plate`: 마우스가 위에 있거나 누르고 있을 때 색
- `Timer`: 남은 시간
- `LegendP1` / `LegendP2`: 문구의 `{key}`를 그 색의 발 키 이름으로 바꾼다 (칸이 없으면 건너뜀)
- `Alarm1~3`: 실수 수만큼 켜고, 켜진 것은 `Textures/Alarm/*_4x4.spriteatlas.json` 16칸을 초당 14칸으로 넘긴다

## 배선 프리셋 (원본 `Data/Connections.csv`)
왼쪽 1~5번이 도착하는 오른쪽 줄 번호. 코드 표는 `WidgetLogic/Minigame/ConveyorPuzzle.cpp`에 있다.

| 그림 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| Wiring01 | 1 | 5 | 2 | 4 | 3 |
| Wiring02 | 3 | 1 | 2 | 5 | 4 |
| Wiring03 | 3 | 5 | 2 | 1 | 4 |
| Wiring04 | 3 | 4 | 2 | 1 | 5 |
| Wiring05 | 2 | 4 | 1 | 5 | 3 |

## 안 가져온 것
- 숫자를 그림에 박은 `T_CV_L_0N_*.png`: 새 아트(`Conveyor.json` `labels: false`)는 번호를 쓰지 않는다
- 키를 그림에 박은 `T_CV_R_*_KeyS/KeyPeriod.png`: 키는 바인딩에 따라 바뀌므로 글자 칸으로 쓴다
- 경고등 `States/` 띠 그림: 낱개 경고등과 같이 쓰지 말라는 원본 안내에 따라 낱개만 쓴다
- `Data/Conveyor.json`의 줄별 고정 불 색과 키: 불 색은 열 때마다 무작위다
