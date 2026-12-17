# 메뉴 위젯 원본 기록

게임이 읽을 파일은 이 폴더의 위젯 8장이다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

| 우리 파일 | 화면 | 원본 |
|---|---|---|
| `WBP_Title.widget.json` | 시작 메뉴 | `WBP_BD_Title_Saved` (+ `WBP_BD_Title_First`, 줄 위치가 같다) |
| `WBP_Esc.widget.json` | 게임 중 Esc 메뉴 | `WBP_BD_ESC` |
| `WBP_Settings.widget.json` | 설정 (탭 4개) | `Settings/WBP_BD_SettingsControls` · `Display` · `Sound` · `Game` |
| `WBP_KeyMapping.widget.json` | 키 매핑 (+ 입력 대기) | `Settings/WBP_BD_KeyMapping` (+ `WBP_BD_KeyCapture`) |
| `WBP_Guide.widget.json` | 조작 가이드 | `Settings/WBP_BD_ControlGuide` |
| `WBP_Clear.widget.json` | 클리어 (탈출 성공) | 원본 없음. 우리 `WBP_Esc` + `WBP_Settings`의 `Heading`으로 만들었다 (아래 "WBP_Clear") |
| `WBP_CreditsButton.widget.json` | 시작 메뉴와 클리어 화면의 크레딧 버튼 | 원본 없음 |
| `WBP_Credits.widget.json` | 크레딧 오버레이 (`CreditsView`) | 원본 없음. 이름은 `Credits_DesignNames`, `Credits_ProgrammingNames`, `Credits_ArtNames`에서 고친다 |

## 가져온 곳
| 항목 | 값 |
|---|---|
| 원본 폴더 | `Game/Content/BabyDoll/UI/Title_ESC_A_Mint_20261215/` |
| 가져온 커밋 | aaa183c (스프라이트 표기 전환 48c3658 반영본) |
| 바뀐 값 보기 | `git diff 48c3658 -- Game/Content/BabyDoll/UI/Title_ESC_A_Mint_20261215` |
| 그림 | `Textures/` (원본 38장 이름을 바꿔 복사 + 우리가 넣은 2장) |
| 글꼴 | 한글: 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf` · 숫자·키: `WidgetLogic/Fonts/BarlowCondensed-Regular.ttf` |

## 공통 규칙
- **버튼은 쓰지 않는다.** 엔진 Button은 비활성이어도 마우스 왼쪽을 가져간다. 원본 Button은 모두 CanvasPanel + 바탕 그림(`*_Plate`)으로 바꿨다. 클릭과 마우스 올림은 지금 메뉴 코드가 칸 위치로 직접 판정한다.
- **켜고 끄는 칸은 알파 1(보임) / 0(숨김)만 쓴다.** 엔진에 숨김 기능이 없고 패널 알파가 자식에게 안 간다. 그래서 숨길 칸은 그림·글자마다 알파를 0으로 둔다.
  - 그래서 슬라이더 홈(원본: 그림 없음, 알파 0.549)은 알파 140짜리 흰 그림 `Slider_Track.png`로 바꾸고 칸 알파는 1로 뒀다. 색은 원본 그대로다.
- **줄 강조는 `Menu_Hover.png`가 기준이다.** 원본에는 메뉴 줄(547×73) 강조만 있다. 설정 줄·키 줄·초기화 버튼의 고른 표시(`*_Highlight`, 처음엔 알파 0)는 아트 확인이 필요하다.
  - 처음엔 `Menu_Hover`를 그대로 늘려 썼는데, 그림 안의 표시선(x15~17)이 같이 늘어나 줄 이름 글자(설정 x25, 키 x21)와 겹쳤다(2026-12-15 화면 확인).
  - 그래서 `Menu_Hover`에서 표시선을 x8~10으로 옮긴 그림 `Highlight_Row`(설정 줄·키 줄)와 표시선을 뺀 `Highlight_Button`(초기화 버튼, 글자가 가운데)을 만들어 9-slice로 늘린다(엔진 1094763, 위젯 `sliceMargin`). 여백은 `Highlight_Row` [12, 6, 6, 6](표시선이 왼쪽 여백 안), `Highlight_Button` [6, 6, 6, 6].
  - 2026-12-16까지는 줄 크기별 그림(`Highlight_Key_503`·`_624`, `Highlight_Row_1130`, `Highlight_Reset_189`)이었다. 9-slice로 바꾸며 지웠다(`Highlight_Key_503` → `Highlight_Row`, `Highlight_Reset_189` → `Highlight_Button`으로 이름만 바꿈).
  - `Menu_Hover`가 바뀌면 이 두 장도 다시 만든다.
- **글자 칸은 크기 자동(sizeToContent)이다.** 코드가 글자를 바꿔도 잘리지 않는다. 가운데·오른쪽 정렬 칸은 slot alignment로 맞췄다.
- **폭이 바뀌는 칸은 오른쪽 끝에 붙였다**(설정 값 칸 `RowN_Value`, 키캡 `Key_*_Cap`). 코드가 폭만 바꾸면 된다. 판 그림은 한 장씩이고 9-slice(`sliceMargin` [6, 6, 6, 6], 모서리 약 4px + 키캡 안쪽 그늘 2px)로 늘린다. 메뉴 그림은 화면 크기 그대로(1배)라 여백 픽셀이 화면 픽셀과 같다.
- 위젯마다 맨 밑에 `Shade`(화면 왼쪽 어둡게)를 깔았다. 지금 메뉴가 쓰는 `UI/title_shade.png`를 `Shade.png`로 복사한 것이다. 원본 시안에는 없다.

## 원본에 없는 칸 (우리가 넣음)
| 칸 | 위젯 | 내용 |
|---|---|---|
| `Shade` | 6장 모두 | 위 설명 |
| `ControlHint` | 6장 모두 | 지금 메뉴의 화면 아래 조작 안내 줄. 왼쪽 아래, 안전 영역 64 위로 자란다. 2줄이면 위로 늘어난다 |
| `ControlKeys`, `ControlKeys_Key1~6` (+ `_Plate`, `_Text`, `_Label`, `_Icon`) | Title | 지금 시작 메뉴 아래 키 줄(왼발, 오른발, 상호작용, 둘러보기, Esc, Enter). 2026-12-16에 KenneyInput 아이콘에서 메뉴 키캡으로 바꿨다(아트가 Kenney 그림 일부를 플랫 키캡으로 덮어써서 모양이 섞였다). 키캡은 `WBP_Guide`의 `Line1_Key1`을 본떴다. 판·글자 색: 1번 P1(`Key_P1`), 2번 P2(`Key_P2`), 3~6번 가이드(`Key_Guide`). 줄 [112, 927], 높이 38(옛 아이콘 줄 52의 가운데). 누르는 동안만 알파 1, 평소 0.45(옛 아이콘 줄과 같음). 자리·모양은 우리가 정함 |
| `Notice`, `Notice_Text`, `Notice_Marker` | Title | 조작 모드 안내(예: "협동 · S / . 교대 이동 · T 상호작용"). Esc의 `Status_line` 모양을 메뉴 끝 + 28 자리에 복사했다. 3줄일 때 코드가 위로 올린다 |
| `Message` | Settings | 원본 `Settings_hint`는 빈 칸이다. 글자 모양은 키 매핑 안내 글자를 따른다. 코드가 줄 수에 맞춰 y를 옮긴다(줄 끝 + 19) |
| `Row9` | Settings | 화면 탭이 9줄이라 9칸을 만들었다. 조작 탭 견본에서는 숨김 |
| `Row10` | Settings | 2026-12-16 화면 탭 10줄(밝기 추가)로 Row9를 복사해 더함. 아트에는 없다 |
| `*_Highlight` | 메뉴·설정·키 줄, 초기화 | 위 "줄 강조" |
| `Key_*_CapText` / `_CapLabel`, `LineN_KeyM_Text` / `_Label` | KeyMapping, Guide | 키캡 글자를 Barlow(키 이름)와 Noto(한글 이름) 두 칸으로 두고 하나만 보인다 |
| `Key_*_CapIcon`, `LineN_KeyM_Icon` | KeyMapping, Guide | 마우스 왼쪽·오른쪽 버튼일 때 글자 대신 보이는 그림 칸. 판 가운데, 높이 26, 폭은 그림 비율대로. 그림은 `Hud/Textures/Mouse_*_Light`(키캡 모양 마우스, `KeyMapping_Flat_20261216`)에 글자 색을 곱한다. 평소 알파 0 |
| `LineN_Key1~4` | Guide | 줄마다 키캡 4칸(WASD 대비). 원본에 없는 칸은 숨김 |

## 이름 대응표 (우리 ← 원본)
### WBP_Title / WBP_Esc
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Title` / `Esc` | `WBP_BD_Title_Saved` / `WBP_BD_ESC` | |
| `Ui` | `Ui` | Title은 `Notice`까지 들어가게 높이만 늘림. 2026-12-16 Title은 5줄이 되면서 `Ui`를 한 줄(81) 위로 올리고(223 → 142) 높이를 81 늘림. 5줄일 때 `Notice`가 원래 자리(화면 y 855)에 오고 아래 키 줄과 안 겹친다. 원본 위치는 아트에 없는 5줄 배치라 우리가 정함 |
| `Logo` | `BabyDollTitle` | |
| `MenuList` | `MenuList` | Title은 `Row5`만큼 높이를 81 늘림 |
| `Row1~4` | Title: `Menu_Continue` · `Menu_StartGame` · `Menu_Settings` · `Menu_Quit` / Esc: `Menu_Resume` · `Menu_Guide` · `Menu_Settings` · `Menu_MainTitle` (Button) | 패널로 바꿈. 줄 내용은 코드가 채운다. Title 견본 글자는 5줄 순서(계속하기 · 게임 시작 · 저장 지우기 · 설정 · 끝내기)로 바꿈. 저장이 없으면 Title은 3줄(코드가 뒤 줄을 숨기고 위에서부터 채운다, `Notice`도 빈 줄만큼 올림) |
| `Row5` (Title만) | 없음 | 2026-12-16 main의 "저장 지우기" 줄(저장이 있을 때)로 시작 메뉴가 5줄이 되어 `Row4`를 복사해 81 아래에 둠. 두 번 눌러 지우는 확인 문구는 줄이 아니라 `Notice`에 나온다(`MenuScreens.cpp`) |
| `RowN_Highlight` | 각 Button의 sprite(`T_BD_MenuHover_Mint`), 알파 0 | 마우스 올림·고름일 때 알파 1 |
| `RowN_Text` | `Menu_*_Text` | |
| `Notice` (Esc) | `Status_line` | |
| `Notice_Text`, `Notice_Marker` | `NoticeText`, `NoticeMarker` | |
| `Close` | `CloseMenu` (Button) | 패널로 바꿈 |
| `Close_Plate` | `CloseMenu`의 sprite | |
| `Close_Key`, `Close_KeyPlate`, `Close_KeyText` | `Kbd`, `PanelArtwork`, `Label_6` | |
| `Close_Text` | `Span` > `Label_7` | Span을 풀고 위치를 더했다 |

원본 강조 상태(`Hover/` 폴더)에서 가져온 값: 강조 줄은 `Menu_*`의 알파 1, 글자 색 (0.846873, 0.921582, 0.879622). 이 색은 위젯에 없어서 코드가 쓴다.

### WBP_Settings
| 우리 | 원본 (조작 탭) | 바꾼 점 |
|---|---|---|
| `Ui` | Display의 `Ui` | 9줄 높이 |
| `Heading` | `Page_heading` > `Label` | |
| `Tabs`, `Tabs_Line` | `Tabs`, `PanelArtwork` | |
| `Tab1~4` | `tab_controls` · `tab_display` · `tab_sound` · `tab_game` (Button) | 패널로 바꿈 |
| `TabN_Plate` | 각 Button의 sprite | 고른 탭 `Tab_On`, 나머지 `Tab_Off` (코드가 바꾼다) |
| `TabN_Text` | `Label_2~5` | 탭 가운데 정렬. 고른 탭 글자 색은 강조색(0.83077, 0.584078, 0.274677), 나머지는 본문색 |
| `Pane` | Display의 `Pane` | 9줄 높이 |
| `Row1~8` | `Row`, `Row_2` … `Row_8` | 줄 내용은 코드가 탭에 맞춰 채운다(`SettingsMenu::Items`와 순서가 같다) |
| `Row9` | Display의 `Row_9` | 조작 탭 견본에서는 숨김 |
| `Row10` | (아트 없음) `Row9` 복사, 한 줄(63.5) 아래 | 2026-12-16 main이 화면 탭에 "밝기"를 더해 10줄이 돼서 추가. `Pane` 높이도 571.5 → 635 |
| `RowN_Plate` | `PanelArtwork_N` | 첫 줄 `Row_First`, 끝 줄 `Row_Last`, 나머지 `Row_Middle` (코드가 줄 수에 맞춰 바꾼다) |
| `RowN_Label` | `Label_N` 묶음 > 글자 | |
| `RowN_Value` | `Row_end` > `setting_*` (Button) | 패널로 바꿈. 오른쪽 끝 1105에 붙임 |
| `RowN_ValuePlate` | Button의 sprite | |
| `RowN_ValueText` | `Span` > 글자 | "켜짐"은 원본에서 강조색이다(코드가 바꾼다) |
| `RowN_ValueArrow` | `Arrow` > `›` | 패널 오른쪽 기준(-22.2). 초기화 줄은 숨김, 글자는 가운데(원본 그대로) |
| `RowN_Slider` (+ `Track`, `Fill`, `Handle`) | `setting_sensitivity` (+ `SliderTrack`, `SliderFill`, `SliderHandle`) | 값 칸 줄에서는 숨김. 채움 폭·손잡이 위치는 코드가 정한다 |
| `RowN_SliderValue` | `Numeric` > 글자 | 오른쪽 끝 1105 정렬 |
| `Message` | `Settings_hint` 자리 | 위 "원본에 없는 칸" |

### WBP_KeyMapping
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Heading` | `Page_heading` > `Label` | |
| `Groups` | `Group_wrap` | |
| `GroupP1` / `GroupP2` / `GroupSolo` | `Key_group` / `_2` / `_3` | |
| `Group*_Plate`, `Group*_Heading`, `Group*_HeadingPlate`, `Group*_Title` | `PanelArtwork_*`, `Group_heading*`, 그 안 그림·글자 | |
| `Key_LeftFoot` | `Key_entry` (`key_left`) | |
| `Key_CoopUse` | `Key_entry_2` (`key_useCoop`) | |
| `Key_CoopRightFoot` | `Key_entry_3` (`key_rightCoop`) | |
| `Key_Camera` | `Key_entry_4` (`Kr`, 마우스 · 고정) | 고를 수 없는 줄 |
| `Key_SoloRightFoot` | `Key_entry_5` (`key_rightSolo`) | |
| `Key_SoloUse` | `Key_entry_6` (`key_useSolo`) | |
| `Key_Forward` · `Key_Back` · `Key_Left` · `Key_Right` · `Key_Sprint` | `Key_entry_7~11` (`key_forward` · `key_back` · `key_moveLeft` · `key_moveRight` · `key_run`) | `Key_Sprint_Plate`는 원본에 없어 숨김 |
| `Key_*_Plate`, `Key_*_Label` | `PanelArtwork_*`, `Span*` > 글자 | |
| `Key_*_Cap` | `key_*` (Button, 알파 0) > `Kbd*`/`Kr*` | 패널로 바꿈. 오른쪽 끝(482 / 603)에 붙임 |
| `Key_*_CapPlate`, `Key_*_CapText`/`_CapLabel` | `Kbd*` 안 그림·글자 | 위 "원본에 없는 칸" |
| `Reset`, `Reset_Plate`, `Reset_Text` | `Key_controls` > `key_reset` (Button), sprite, `Label_27` | 패널로 바꿈 |
| `Message` | `Settings_hint` > `Label_28` | |

입력 대기(`WBP_BD_KeyCapture`)는 따로 만들지 않았다. 원본과 키 매핑의 차이는 세 가지뿐이라 코드가 바꾼다.
1. 그 줄 키캡 그림 `Key_Capture`, 폭 최소 103(원본 103.2)
2. 키캡 글자 "입력 대기" (Noto 20, 강조색 0.83077, 0.584078, 0.274677)
3. `Message` "사용할 키를 누르세요 · Esc 취소"

### WBP_Guide
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Heading` | `Page_heading` > `Label` | |
| `Lines` | `Guide_list` | |
| `Line1~5` | `Guide_line`, `_2` … `_5` | |
| `LineN_Plate` | `PanelArtwork_*` | |
| `LineN_Keys` | `Guide_keys*` | |
| `LineN_Key1~4` (+ `_Plate`, `_Text`, `_Label`) | `Kbd*` / `Kr*` | 키 수·글자·폭은 코드가 키 설정에 맞춰 바꾼다 |
| `LineN_Text` | `Span*` > 글자 | |

## 그림 이름 대응표 (`Textures/`)
| 우리 | 원본 (`Textures/` 또는 `Textures/Controls/`) | 쓰는 곳 |
|---|---|---|
| `Logo` | `T_BD_Title_A_ProtestRevolution` | Title·Esc |
| `Menu_Hover` | `T_BD_MenuHover_Mint` | 메뉴 줄 강조 (Title·Esc·Clear) |
| `Highlight_Row` | 없음 (`Menu_Hover`에서 만듦, 표시선 x8~10) | 설정 줄·키 줄 강조 (9-slice [12, 6, 6, 6]) |
| `Highlight_Button` | 없음 (`Menu_Hover`에서 만듦, 표시선 없음) | 키 초기화 버튼 강조 (9-slice) |
| `Notice_Diamond` | `T_BD_Notice_Diamond` | 안내 줄 |
| `Close_Plate`, `Key_Close_62` | `Plate_fbfb4621c638`, `Plate_73e056ab989f` | Esc 닫기 |
| `Tabs_Line`, `Tab_On`, `Tab_Off` | `Plate_60fc0bc11afa`, `Plate_8666c093e497`, `Plate_3d166732b28c` | 설정 탭 |
| `Row_First`, `Row_Middle`, `Row_Last` | `Plate_5d1d9ce6fd6e`, `Plate_d3c5a5477608`, `Plate_a03009355f38` | 설정 줄 |
| `Value_Plate` | `Plate_6107d51a06b2` (132 폭) | 설정 값 칸 (9-slice, 최소 132). 원본의 154·173·328 폭 판 3장(`Plate_9a56be9e0735`, `Plate_8844efbc6add`, `Plate_2dc33e677025`)은 같은 그림의 폭만 다른 것이라 지웠다 |
| `Group_Small`, `Group_Large` | `Plate_11f0121fa5d0`, `Plate_fefa555bea12` | 키 묶음 |
| `GroupHeading_P1`, `_P2`, `_Solo` | `Plate_a1fbc9e5bc55`, `Plate_f09adc323df6`, `Plate_6b0906be4bbf` | 키 묶음 제목 |
| `KeyRow_Small_A`, `_B` | `Plate_0fd0b5515f07`, `Plate_4d2b5e229f78` | P1·P2 키 줄 (번갈아) |
| `KeyRow_Large_A`, `_B` | `Plate_9a6ef9e93730`, `Plate_26bc48972d1c` | 솔로 키 줄 (번갈아) |
| `Key_P1` | `Plate_bf1fe238b150` (46 폭) | P1 키캡 (파란 테두리) |
| `Key_P2` | `Plate_edcae7222497` (46 폭) | P2 키캡 (분홍 테두리). 137 폭 `Plate_779e0172007f`는 지웠다 |
| `Key_Solo` | `Plate_feefe4f42748` (46 폭) | 솔로 키캡. 64·140 폭 `Plate_0f98f835f11b`, `Plate_c85b0a1f2e2c`는 지웠다 |
| `Key_Capture` | `Plate_b515756ccf1e` (103 폭) | 입력 대기 키캡 |
| `Button_189` | `Plate_10cc2c1e06a3` | 기본 키로 초기화 |
| `Guide_Line` | `Plate_481a2bf1084f` | 가이드 줄 |
| `Key_Guide` | `Plate_1b119e46f7bc` (46 폭) | 가이드 키캡, 시작 메뉴 아래 키 줄 3~6번. 54·79·122·140 폭(`Plate_f131f71aa45e`, `Plate_2ec3bef15126`, `Plate_db458069a55c`, `Plate_3787211c5514`)은 지웠다 |
| `Shade` | (원본 없음) `UI/title_shade.png` 복사 | 화면 어둡게 |
| `Slider_Track` | (원본 없음) 4×4 흰색, 알파 140 | 슬라이더 홈 |

## 안 가져온 것
- `Hover/` 폴더 11장: 강조 상태 견본이다. 바뀐 값(알파·글자 색)만 위에 적었다.
- `WBP_BD_Title_First`: `Title_Saved`와 줄 위치가 같아서 한 장으로 합쳤다.
- `WBP_BD_KeyCapture`: 위 "입력 대기" 참고.
- `Fonts/ProtestRevolution`: 로고가 그림(`Logo.png`)이라 안 쓴다. `Fonts/NotoSansCJKkr-OFL.txt`: 공용 Noto를 쓴다.
- 클리어 화면("탈출 성공"): 원본에 없다. 2026-12-15 결정으로 Esc 메뉴와 떼어 따로 만들었다(`WBP_Clear`, 아래).

## WBP_Clear (원본 없음)
지금 코드에서는 타이틀·Esc·클리어가 메뉴 코드 한 벌(context 0/1/2)을 같이 써서 클리어 화면이 Esc 메뉴처럼 보였다. 새 위젯에서는 따로 둔다. 아트가 클리어 화면을 주면 이 파일을 그걸로 바꾼다.

| 우리 | 가져온 곳 | 바꾼 점 |
|---|---|---|
| `Clear` | 우리 `WBP_Esc`의 `Esc` | 이름만 |
| `Shade`, `Ui`, `Logo` | `WBP_Esc` 그대로 | `Ui`는 기록 줄까지 들어가게 높이만 바꿈(545) |
| `Heading` | 우리 `WBP_Settings`의 `Heading` (Noto 66, 제목색) | 글자 "탈출 성공", 로고 아래 y 206, 크기 자동 |
| `MenuList`, `Row1~2` | `WBP_Esc`의 `Row1~2` | 줄 2개("다시 하기" / "타이틀로"), y 330 |
| `Notice`, `Notice_Text`, `Notice_Marker` | `WBP_Esc`의 `Notice` | 클리어 기록 한 줄. 견본 글자 "클리어 시간 00:00 · 잡힌 횟수 0"은 코드가 채운다. 메뉴 끝 + 28 |
| `ControlHint` | `WBP_Esc` | "Esc 돌아가기"를 뺐다. 클리어에서는 Esc가 안 먹는다 |

뺀 것: `Close`(Esc 닫기 배지). 같은 이유다.

## 코드 연결
화면 연결 코드는 `Game/Source/BabyDoll/WidgetLogic/Menu/`에 있다. 칸 이름을 바꾸면 이 코드도 같이 바꿔야 한다(못 찾으면 로그를 남기고 옛 메뉴 화면이 나온다).

| 코드 | 위젯 | 바꾸는 칸 |
|---|---|---|
| `MenuListView` | Title, Esc, Clear | `RowN_Text` 글자·색, `RowN_Highlight`, `Notice`(위치·글자), `ControlKeys_KeyN*`(키캡 글자·폭·위치·알파), `ControlHint` |
| `SettingsView` | Settings | `TabN_Plate`(Tab_On/Off), `TabN_Text` 색, `RowN_*` 전부, `Message`(글자·위치), `ControlHint` |
| `KeyMappingView` | KeyMapping | `Key_*_Highlight`, `Key_*_Label` 색, `Key_*_Cap*`(판·폭·글자), `Reset_Highlight`, `Reset_Text` 색, `Message`, `ControlHint` |
| `GuideView` | Guide | `LineN_KeyM*`(판·폭·글자·위치), `LineN_Text`, `ControlHint` |
| `MenuParts` | 공용 | 상태 색 값, "Esc 닫기"(`Close`) 클릭 판정, 키캡(글자 또는 마우스 그림, 판 폭) |
| `MenuScreens` | 공용 | 화면 하나만 띄우기, 마우스 아래 칸 찾기 |

코드에 있는 배치 값:
- 값 칸 폭 = 글자 앞 여백(14) + 글자 폭 + 화살표 자리 30. `Reset`(되돌리기) 줄은 글자를 가운데에 둔다.
- 키캡 폭 = 글자 폭(마우스 그림이면 그림 폭) + 16, 최소 46(입력 대기 103). 판은 9-slice라 그 폭 그대로다.
- 9-slice 여백·최소 폭은 `MenuParts.h`(`KeyCapSlice`, `ValueSlice`, `KeyCapMinWidth`, `CaptureMinWidth`, `ValueMinWidth`)에 있다. 줄 강조 여백은 위젯 파일 값이다.
- 시작 메뉴 아래 키 줄 간격은 `ControlKeys_Key1`·`Key2` 자리에서 잰다(12).
- 설정 `Message` 위치 = 마지막 줄 끝 + (위젯 견본 8줄 기준 간격 19).
- 조작 가이드 키캡 간격은 `Line1_Key1`·`Line1_Key2` 자리에서 잰다(10).
- 화면 전체 흐리게(시작 메뉴 → 게임 전환)는 모든 칸 알파 × fade로 한다. 위젯 파일 알파가 기준이다.
