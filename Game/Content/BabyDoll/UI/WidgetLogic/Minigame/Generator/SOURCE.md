# 발전기 위젯 원본 기록

게임이 읽는 파일은 이 폴더의 `WBP_Generator.widget.json` 하나다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

## 가져온 곳
| 항목 | 원본 |
|---|---|
| 기본 배치 (점 추적 중) | `Game/Content/BabyDoll/UI/GeneratorStudy/WBP_Generator_A_Tracking.widget.json` |
| 놓친 상태 (커서, 좁은 칸) | `Game/Content/BabyDoll/UI/GeneratorStudy/WBP_Generator_A_Lost.widget.json` |
| 완료 상태 (체크 표시) | `Game/Content/BabyDoll/UI/GeneratorStudy/WBP_Generator_A_Complete.widget.json` |
| 가져온 커밋 | aaa183c (스프라이트 표기 전환 48c3658 반영본) |
| 새 아트 (12-16) | `Game/Content/BabyDoll/UI/Generator_RoundSiren_20261216/WBP_Generator_RoundSiren_A_Tracking·Lost·Complete.widget.json` |
| 비상등 회전·소리 규격 | `Game/Content/BabyDoll/UI/Generator_RoundSiren_20261216/Siren.json` |
| 취소 버튼 | `Game/Content/BabyDoll/UI/Minigames_Art_20261216/Shared/WBP_MG_Cancel.widget.json` |
| 새 아트 커밋 | 3720fc9, 181f5e2 |

A안(`Integrated_*` 그림)을 쓴다. 바뀐 값 보기: `git diff 48c3658 -- Game/Content/BabyDoll/UI/GeneratorStudy`,
`git log -- Game/Content/BabyDoll/UI/Generator_RoundSiren_20261216`

12-16 새 아트에서 바뀐 것: 발전 칸이 초록(`Integrated_Cell_Green.png`), 바늘·판정 칸이 파랑
(`TimingNeedle_Blue`, `TimingWindow_Blue_*`), 판정 키가 플랫 키캡(`Minigame/Shared/Textures/Key_P1_Default.png`) + IBM Plex 글자,
작은 경고등이 회전하는 원형 비상등(`Siren_On/Off`, 시트 `Textures/Siren/Siren_6x4.png`), 완료 표시가 `Complete_Green.png`,
"Esc 닫기" 그림이 공용 취소 버튼. `ProgressCount`와 `LockRing`은 새 아트에서 쓰지 않아 뺐다.
배경·판·추적 화면·눈금·커서 그림은 바이트까지 같아 그대로다.
비상등 안은 둘이다(`Minigames_Art_20261216/Generator`의 판 위 가운데 막대형, `Generator_RoundSiren_20261216`의 원형).
커밋 설명이 "최신"이라고 한 원형의 A안(판 오른쪽)을 쓴다.

세 상태 시안은 칸 구성이 조금씩 달라서 한 장으로 합쳤다. 배치는 Tracking을 따르고,
다른 상태에만 있는 칸은 같은 자리에 넣고 알파로 켜고 끈다.

## 이름 대응표 (우리 ← 원본)
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Generator` | `WBP_Generator_A_Tracking` | |
| `Artboard` | `MainConsole` | |
| `Background` | `FactoryBackground` | |
| `Plate` | `ControlPlate` | |
| `Tracking`, `TrackingBezel`, `TrackingGrid` | 같은 이름 | |
| `Target` | 같은 이름 | 위치는 코드가 정한다 |
| `Cursor` | `MouseCursor` (Lost에만 있음) | 처음엔 숨김 |
| `Completed` | `Completed` (Complete에만 있음) | 처음엔 숨김 |
| `Power`, `BatteryBezel` | 같은 이름 | `Power` 폭은 아트 582(전에는 `ProgressCount` 자리까지 709.2) |
| `Cell1~5` | `Cell01~05` | |
| `Timing`, `TimingBezel`, `TimingTrack`, `TimingTicks`, `TimingNeedle` | 같은 이름 | 바늘 위치는 코드가 정한다 |
| `TimingWindow` | `TimingWindow_Wide` (Lost는 `TimingWindow_Narrow`) | 그림과 위치·폭은 코드가 정한다 |
| `TimingKey` | `TimingKey` (Button) | 패널로 바꿈. 이 화면은 발 키로만 받으므로 마우스 클릭을 가져가지 않게 했다 |
| `TimingKey_Plate` | `TimingKey`의 sprite | 버튼 그림을 이미지 칸으로 뺐다 |
| `TimingKey_Key` | `KeyLegend` (글자 S, IBM Plex 61.42) | 가로 가운데·위쪽 기준 칸으로 바꿈. 아래 "판정 키 글자 칸" |
| `TimingKey_KeyDot`, `TimingKey_KeyWide`, `TimingKey_KeyIcon` | (새로 만듦) | 마침표, 한글(Noto), 마우스 그림 |
| `WarningLamp` | 같은 이름 | 원형 비상등 A안 자리 [1248, 300, 360, 360] |
| `Close` | `Close` (Button, `Shared/WBP_MG_Cancel`) | 패널로 바꿈. 컨베이어 SOURCE.md "취소 버튼"과 같다 |
| `Close_Plate`, `Close_Esc`, `Close_Caption` | `Close`의 sprite, `Cancel_Esc`, `Cancel_Caption` | |

### 판정 키 글자 칸
컨베이어 오른쪽 키와 같은 규칙(`WidgetLogic/Hud/KeyGlyph`)이다. 판 93.6, 엔진 줄 높이 = 1.3 × 글자 크기.
- S: 아트 상자 가운데 y 43.88 → 위 43.88 − 0.65 × 61.42 = 3.96
- 마침표: 아트에 없다. 컨베이어 아트 비율(마침표 크기 = S × 1.929, 가운데 = S 가운데 − 0.607 × S 크기)로 118.45, 위 −70.4
- 한글: Noto 32.8(= S × 28/52.5, 컨베이어와 같은 비율), 위 19.9
- 마우스 그림: 93.6 × 44/64 = 64.4, 판 가운데
- 키 이름이 75보다 넓으면 16까지 줄인다(`GeneratorView.cpp`의 `MaxGlyphWidth`)

## 우리가 넣은 안내 글자 (원본 없음)
문구는 UI 기획서 v2 27장을 따른다. 아트가 정식 글꼴·문구를 주면 이 칸들을 바꾼다.
글꼴은 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf`. 색은 아트 시안 `Interaction_PlayerColors_20261215`의 값이다. 컨베이어와 같은 스타일이다.

| 칸 | 문구 | 크기 · 색 |
|---|---|---|
| `Title` | 동력 발전기 | 28 · 본문색 |
| `PowerLabel` | 발전 | 21 · 안내색 |
| `NoiseText` | 소리 큼 | 22 · 경고 빨강(옛 화면 색). 비상등 테두리 바로 아래 가운데 [1428, 622] |
| `TrackingGuide` | 점 위에 커서 유지 | 22 · 안내색 |
| `TimingGuide` | 바늘이 파란 칸에 들어오면 발 버튼 | 22 · 안내색 |

## 코드가 바꾸는 것 (`Game/Source/BabyDoll/WidgetLogic/Minigame/GeneratorView.cpp`)
- `Target`: 점 자리(`TrackingGrid` 안)
- `Cursor`: 온라인에서만 커서 자리에 보인다. 한 PC에서는 OS 커서가 보이므로 끈다
- `Cell1~5`: 판정 성공 수만큼 `Integrated_Cell_Green.png`, 나머지는 `Integrated_Cell_Off.png`
  - 필요 수가 5보다 적으면(설정 '미니게임 난이도' 쉬움은 3칸) 남는 칸을 숨기고, 보이는 칸을 Cell1 왼쪽~Cell5 오른쪽 사이에 고르게 다시 놓는다(칸 사이 틈 그대로, 그림은 가로로 늘림). 아트에는 5칸 배치만 있어 코드가 정한 모양이다(2026-12-16).
- `TimingNeedle`: 바늘 자리(`TimingTrack` 폭 기준)
- `TimingWindow`: 판정 칸 자리와 폭(규칙과 같은 식). 커서가 점 위면 `TimingWindow_Blue_Wide.png`, 아니면 `TimingWindow_Blue_Narrow.png`
- `TimingKey_Key…`: 판정 키 이름. 영문·마침표·한글·마우스 그림 중 맞는 칸만 켠다
- `WarningLamp`: 발전이 끝나기 전에는 `Textures/Siren/Siren_6x4.spriteatlas.json` 24칸을 초당 24칸(한 바퀴 1초)으로 넘기고,
  끝나면 `Siren_Off.png`. 시트를 못 읽으면 위젯 파일의 `Siren_On.png` 그대로(돌지 않음)
- `Close_Plate`: 마우스가 위에 있거나 누르고 있을 때 색

비상등이 도는 동안 경고음 루프를 같이 켠다. 큐 `generator_siren`(`Config/AudioCues.json`,
`Audio/Final/UI/Generator_Siren_Loop.wav`, 2D, 1초 루프). 화면이 내려가면(완료·취소·Esc) 같이 멈춘다.
음량은 1(원본 파일이 이미 작다: 최대 −15 dBFS, 평균 −22 dBFS). 게임에서 들어 보고 큐 음량을 맞춘다.

마우스를 추적 칸 0~1 좌표로 바꿀 때도 `TrackingGrid`의 자리를 쓴다.

## 안 가져온 것
- B안 그림(`Split_*.png`)과 원형 비상등 B안 자리: A안을 쓴다
- 막대형 비상등(`Minigames_Art_20261216/Generator`의 `Siren_On/Off`, 다른 `Siren_6x4.png`): 원형을 쓴다
- 숫자를 그림에 박은 `Count_N_of_5.png`, `ProgressCount`, `LockRing`: 새 아트가 쓰지 않는다
- `Siren_Off.png`, `Complete_Green.png`: 복사는 해 뒀다. 지금 규칙은 성공하는 순간 창을 닫아 완료 화면이 안 보인다
