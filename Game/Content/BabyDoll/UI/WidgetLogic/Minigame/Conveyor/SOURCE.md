# 컨베이어 제어판 위젯 원본 기록

게임이 읽는 파일은 이 폴더의 `WBP_Conveyor.widget.json` 하나다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

## 가져온 곳
| 항목 | 원본 |
|---|---|
| 메인 화면 | `Game/Content/BabyDoll/UI/Conveyor_Clean_20261215/WBP_CV_Main.widget.json` |
| 경고등 | `Game/Content/BabyDoll/UI/Conveyor_Clean_20261215/WarningLights/WBP_CV_Alarm_00_Ready.widget.json` |
| 가져온 커밋 | 8ab1521, 2bb7988 (스프라이트 표기 전환 48c3658 반영본) |

바뀐 값 보기: `git diff 48c3658 -- Game/Content/BabyDoll/UI/Conveyor_Clean_20261215`

## 이름 대응표 (우리 ← 원본)
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Conveyor` | `WBP_CV_Main` | |
| `Artboard` | `Panel_1920x1080` | |
| `Background`, `Wires` | 같은 이름 | |
| `TimerUnlit`, `Timer` | `Timer_Unlit`, `Timer` | |
| `InputN` (N=1~5) | `Input_0N` (Button) | 패널로 바꿈. 이 화면은 발 키로만 받으므로 마우스 클릭을 가져가지 않게 했다 |
| `InputN_Plate` | `Input_0N`의 sprite | 버튼 그림을 이미지 칸으로 뺐다 |
| `InputN_Number` | `Number_0N` | |
| `LampN` | `LED_0N` | |
| `OutputN` | `Output_0N` (Button) | 패널로 바꿈 |
| `OutputN_Plate` | `Output_0N`의 sprite | |
| `OutputN_Key` | `Key_0N` (글자 S 모양) | 가로 가운데 정렬로 바꿈(키 이름이 S가 아니어도 판 가운데에 오게) |
| `OutputN_KeyDot` | `Key_03` (마침표 모양, 크기 90) | 마침표용 칸을 줄마다 따로 둠 |
| `Alarm1~3` | `WarningLight_01~03` (경고등 위젯) | |
| `Close` | 발전기 `Close` 그림 (`GeneratorStudy/Textures/Close_Esc.png`) | 컨베이어 원본에는 없어서 발전기와 같은 그림·자리로 넣음 |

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
- `InputN_Plate`: `T_CV_L_Blank_Idle/Correct/Wrong.png`, 누른 상태면 `InputN_Number`가 4px 아래
- `LampN`, `OutputN_Plate`: 불 색(파랑/핑크)에 맞는 그림
- `OutputN_Key` / `OutputN_KeyDot`: 불 색에 맞는 발 키 이름. 마침표면 `KeyDot`을 켠다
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
- 숫자를 그림에 박은 `T_CV_L_0N_*.png`: 번호는 글자 칸으로 쓴다
- 키를 그림에 박은 `T_CV_R_*_KeyS/KeyPeriod.png`: 키는 바인딩에 따라 바뀌므로 글자 칸으로 쓴다
- 경고등 `States/` 띠 그림: 낱개 경고등과 같이 쓰지 말라는 원본 안내에 따라 낱개만 쓴다
- `Data/Conveyor.json`의 줄별 고정 불 색과 키: 불 색은 열 때마다 무작위다
