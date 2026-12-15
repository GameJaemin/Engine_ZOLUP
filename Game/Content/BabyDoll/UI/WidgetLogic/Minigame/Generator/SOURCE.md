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

A안(`Integrated_*` 그림)을 쓴다. 바뀐 값 보기: `git diff 48c3658 -- Game/Content/BabyDoll/UI/GeneratorStudy`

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
| `Target`, `LockRing` | 같은 이름 | 위치는 코드가 정한다 |
| `Cursor` | `MouseCursor` (Lost에만 있음) | 처음엔 숨김 |
| `Completed` | `Completed` (Complete에만 있음) | 처음엔 숨김 |
| `Power`, `BatteryBezel` | 같은 이름 | |
| `Cell1~5` | `Cell01~05` | |
| `ProgressCount` | 같은 이름 | |
| `Timing`, `TimingBezel`, `TimingTrack`, `TimingTicks`, `TimingNeedle` | 같은 이름 | 바늘 위치는 코드가 정한다 |
| `TimingWindow` | `TimingWindow_Wide` (Lost는 `TimingWindow_Narrow`) | 그림과 위치·폭은 코드가 정한다 |
| `TimingKey` | `TimingKey` (Button) | 패널로 바꿈. 이 화면은 발 키로만 받으므로 마우스 클릭을 가져가지 않게 했다 |
| `TimingKey_Plate` | `TimingKey`의 sprite | 버튼 그림을 이미지 칸으로 뺐다 |
| `TimingKey_Legend` | `KeyLegend` | |
| `TimingKey_Text` | (새로 만듦) | 판정 키가 S가 아닐 때 쓰는 글자 칸. 색은 `KeyLabel_S.png`의 남색 |
| `WarningLamp` | 같은 이름 | |
| `Close` | `Close` (Button) | 이미지 칸으로 바꿈. 닫기는 Esc와 사용 키가 한다 |

## 우리가 넣은 안내 글자 (원본 없음)
문구는 UI 기획서 v2 27장을 따른다. 아트가 정식 글꼴·문구를 주면 이 칸들을 바꾼다.
글꼴은 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf`. 색은 아트 시안 `Interaction_PlayerColors_20261215`의 값이다. 컨베이어와 같은 스타일이다.

| 칸 | 문구 | 크기 · 색 |
|---|---|---|
| `Title` | 동력 발전기 | 28 · 본문색 |
| `PowerLabel` | 발전 | 21 · 안내색 |
| `NoiseText` | 소리 큼 | 22 · 경고 빨강(옛 화면 색) |
| `TrackingGuide` | 점 위에 커서 유지 | 22 · 안내색 |
| `TimingGuide` | 바늘이 초록 칸에 들어오면 발 버튼 | 22 · 안내색 |

## 코드가 바꾸는 것 (`Game/Source/BabyDoll/WidgetLogic/Minigame/GeneratorView.cpp`)
- `Target`, `LockRing`: 점 자리(`TrackingGrid` 안). 커서가 점 위면 `LockRing`을 켠다
- `Cursor`: 온라인에서만 커서 자리에 보인다. 한 PC에서는 OS 커서가 보이므로 끈다
- `Cell1~5`: 판정 성공 수만큼 `Integrated_Cell_On.png`, 나머지는 `Integrated_Cell_Off.png`
- `ProgressCount`: `성공 / 필요` 글자
- `TimingNeedle`: 바늘 자리(`TimingTrack` 폭 기준)
- `TimingWindow`: 판정 칸 자리와 폭(규칙과 같은 식). 커서가 점 위면 `TimingWindow_Wide.png`, 아니면 `TimingWindow_Narrow.png`
- `TimingKey_Legend` / `TimingKey_Text`: 판정 키가 S면 그림, 아니면 글자

마우스를 추적 칸 0~1 좌표로 바꿀 때도 `TrackingGrid`의 자리를 쓴다.

## 안 가져온 것
- B안 그림(`Split_*.png`): A안을 쓴다
- 숫자를 그림에 박은 `Count_N_of_5.png`: 필요 수가 바뀔 수 있어 글자 칸으로 쓴다
- `Warning_Off.png`, `Complete_Check.png`: 복사는 해 뒀다. 지금 규칙은 성공하는 순간 창을 닫아 완료 화면이 안 보인다
