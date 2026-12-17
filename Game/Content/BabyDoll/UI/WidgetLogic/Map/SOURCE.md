# 지도 위젯 원본 기록

게임이 읽는 파일은 이 폴더의 위젯 파일이다. 아트 폴더는 읽지 않는다.
아트가 원본을 고치면 아래 대응표로 칸을 찾아 텍스처와 위치 값만 손으로 옮긴다.

| 우리 파일 | 화면 | 원본 |
|---|---|---|
| `WBP_Map_1F.widget.json` | 지도 · 1층 전시관 | `InGameReview/WBP_BD_Map_1F` (+ `1FBrowse`) |
| `WBP_Map_B1U.widget.json` | 지도 · 지하 1층 상층 | `InGameReview/WBP_BD_Map_B1U` (+ `B1UBrowse`) |
| `WBP_Map_B1L.widget.json` | 지도 · 지하 1층 하층 | `InGameReview/WBP_BD_Map_B1L` (+ `B1LBrowse`) |

- 안내판 모양 `WBP_BD_Map_1FPoster` / `1FPosterBrowse`는 아직 옮기지 않았다(2026-12-16 사용자: 일반 평면도를 쓰고, 안내판 모양은 나중에 바꿀 수 있게만 둔다). 바꿀 때는 이 폴더에 위젯 한 장을 더 만들고, 핀 자리를 그 그림 기준으로 다시 잰다(아래 "평면도와 월드").
- `…Browse`(다른 층에서 열람)는 같은 파일에서 `CurrentLocation`만 뺀 것이다. 따로 옮기지 않고 코드가 핀을 숨긴다.

## 가져온 곳
| 항목 | 값 |
|---|---|
| 원본 폴더 | `Game/Content/BabyDoll/UI/InGameReview/` |
| 가져온 커밋 | d8abb1d (지도 위젯은 c5acbd9에서 들어옴. 원본은 옛 `texture` 표기, 우리 파일은 `sprite` 표기) |
| 바뀐 값 보기 | `git diff d8abb1d -- Game/Content/BabyDoll/UI/InGameReview` |
| 그림 | `Textures/` (원본 `InGameReview/Textures/`의 `MapPanel`, `MapInset`, `MapTabActive`, `MapTabIdle`, `MapPin`, `LocationPlate`, `MapKey`, `MapClose`, `Floor_1F`, `Floor_B1U`, `Floor_B1L` 11장을 같은 이름으로 복사) |
| 글꼴 | 한글: 공용 `Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf` · 키 글자: `WidgetLogic/Fonts/BarlowCondensed-SemiBold.ttf` (둘 다 원본 `InGameReview/Fonts/`와 같은 파일) |
| 변환 | 세 장 모두 같은 규칙으로 옮겼다(아래). 칸 이름은 원본 그대로다 |

## 공통 규칙
- **버튼은 쓰지 않는다.** 엔진 Button은 비활성이어도 마우스 왼쪽을 가져간다(메뉴 위젯과 같은 규칙). 원본 Button(층 탭 3개, 닫기)은 CanvasPanel + 바탕 그림(`<이름>_Plate`)으로 바꾸고, 안쪽 `…Content` 패널은 풀어서 칸을 바로 아래에 뒀다. 자리는 원본과 같다.
- **층 탭:** 원본은 보는 층의 탭만 `MapTabActive` + 밝은 글자, 나머지는 `MapTabIdle` + 회색 글자다. 세 장이 이 점만 다르다. 코드가 보는 층에 맞춰 바꾼다.
- **닫기:** 세 층에서 `CloseMap` 패널 전체를 왼쪽 클릭하면 상호작용 키와 같은 경로로 지도 창을 닫는다. `Esc`로도 닫을 수 있다.
- **켜고 끄는 칸은 알파 1(보임) / 0(숨김)만 쓴다.** 엔진에 숨김 기능이 없고 패널 알파가 자식에게 안 간다. `CurrentLocation`은 칸(`Pin`, `PinLabelPlate`, `PinLabel`)마다 알파를 바꾼다.
- 화면 배치: `DesignCanvas` 1920×1080을 화면 가운데에 둔다(원본 그대로).

## 원본에 없는 칸 (우리가 넣음)
| 칸 | 위젯 | 내용 |
|---|---|---|
| `Tab_<층>_Plate`, `CloseMap_Plate` | 세 장 | 원본 Button의 그림. 위 "버튼은 쓰지 않는다" |
| `CloseTDot`, `CloseTWide` | 세 장 | 닫기 키 글자 `CloseT`와 함께 KeyGlyph 칸 세 개(초반 안내 작은 키와 같은 규칙). `CloseTDot`은 마침표 키용 Barlow 27(키 판 가운데 28에서 27 × 0.91 위 = 3.5), `CloseTWide`는 한글·화살표 이름(우클릭, ↑ 등)용 Noto 22. Barlow에 한글이 없다. 둘 다 평소 알파 0, 코드가 키 이름에 맞는 칸 하나만 켠다 |
| `CloseTIcon` | 세 장 | 상호작용 키가 마우스 왼쪽·오른쪽 버튼일 때 닫기 키 판에 글자 대신 그리는 마우스 그림 22×22(키 판 가운데 [27, 17]). `Hud/Textures/Mouse_*_Light`(닫기 키 판이 어둡다). 평소 알파 0 |
| `FloorHint`, `FloorHint_KeyLeft` / `_KeyRight`, `FloorHint_LeftText` / `_RightText`, `FloorHint_Label` | 세 장 | 층 선택 안내 "← → 층 선택"(2026-12-16 사용자: 화살표와 안내 문구를 넣는다). 문구는 옛 지도 화면 안내 글자에서 가져왔다. 닫기 버튼과 같은 키 판(`MapKey` 48×30) 두 개에 화살표(Noto 22, 밝은 글자, Barlow에 화살표가 없다) + 회색 글자(Noto 24, `FloorTitle` 색). 바탕 판 없이 닫기 바로 왼쪽 같은 줄 [1306, 912]. 키 판 세로는 닫기 키 판(899 + 13), 글자 세로는 닫기 글자(899 + 9)와 같다. 자리·모양은 우리가 정함 |

## 이름 대응표 (우리 ← 원본)
| 우리 | 원본 | 바꾼 점 |
|---|---|---|
| `Map_1F` / `Map_B1U` / `Map_B1L` | `WBP_BD_Map_<층>` | |
| `DesignCanvas` | 같은 이름 | |
| `MapPanel`, `MapTitle`, `FloorTitle`, `MapInset` | 같은 이름 | `FloorTitle` 글자·폭은 층마다 다르다(원본 그대로) |
| `Tab_1F`, `Tab_B1U`, `Tab_B1L` | 같은 이름 (Button) | 패널로 바꿈 |
| `TabLabel_<층>` | `Tab_<층>Content` > `TabLabel_<층>` | Content 패널을 풂. 자리는 원본 값(왼쪽 정렬 칸) 그대로 |
| `PlanAndLabels`, `FloorPlan` | 같은 이름 | 1F·B1U·B1L 모두 [205, 215] 1510×624 |
| `Room_N_M` | 같은 이름 | 방 이름 한 줄씩. 1F는 `Room_0`~`Room_13`이 맵 파일의 방 영역(Room Area) 14개 순서와 같다 |
| `CurrentLocation`, `Pin`, `PinLabelPlate`, `PinLabel` | 같은 이름 | 원본 자리는 견본이다. 코드가 핀 자리로 옮긴다 |
| `CloseMap` | 같은 이름 (Button) | 패널로 바꿈 |
| `KeyT`, `KeyEsc`, `CloseEsc`, `CloseLabel` | `CloseMapContent` > 같은 이름 | Content 패널을 풂 |
| `CloseT` | `CloseMapContent` > `CloseT` ("T", Barlow 22) | 상호작용 키를 바꾸면 이름이 바뀌므로 가로 가운데 정렬 + 내용 크기로 바꿈. 가운데 x = 키 판 왼쪽 14 + 24 = 38(키 판 가운데). 원본 칸 가운데(33 + 9 = 42)는 왼쪽 정렬 칸에 여백이 붙은 값이다. 세로는 원본 값 |

## 데이터 `MapPlans.json`
코드(`Game/Source/BabyDoll/WidgetLogic/Map/MapPlan`)가 읽는다. 아트가 평면도를 바꾸거나 레벨 쪽이 지도 물체를 옮기면 여기만 고친다.

| 키 | 뜻 |
|---|---|
| `floors` | 층 목록. 순서가 ←/→ 순서다(1F → B1U → B1L). `id`와 위젯 파일 경로 |
| `objects` | 지도를 여는 물체. `designID`, 물체가 있는 층 `floor`(위 `id`), 물체 월드 위치 `world` [x, z], 핀 끝 자리 `pin` [x, y](평면도 좌표) |
| `matchRadius` | 물체의 지금 자리와 `world`가 이 거리(cm) 안이어야 새 지도로 연다. 기본 100 |

- 같은 `designID`를 레벨마다 다른 자리에 두었으면 줄을 하나씩 더 적는다. 코드는 지금 자리에서 가장 가까운 줄을 쓴다.

- 데이터에 없는 물체, `world`에서 `matchRadius`보다 먼 물체(다른 맵의 같은 designID, 옮긴 물체)는 옛 지도 화면을 쓰고 경고 로그를 남긴다. 로그에 지금 자리가 찍힌다.
- 지금 `pin`은 실측 자리가 아니다. 두 물체 모두 메인홀 한가운데라 실측 자리에 핀을 꽂으면 "메인홀" 글자(`Room_4_0`, [632.5, 335.1] 74×36, 아래 끝 371)를 가린다. 2026-12-16 사용자: 글자 옆으로 옮긴다(a안). 핀 머리가 글자 칸 아래 4px에 오도록 핀 끝 y를 418로 내렸다(우리가 정함).

| 물체 | `world` | 실측 핀 | 쓰는 핀 |
|---|---|---|---|
| 안내판 `L1:map_stand` | (−498, 2772) | (649, 406) | (649, 418) |
| 안내판 `L1:map_stand` (L_1F_BabyDoll, 옮긴 자리) | (−331, 2860) | (668, 441) | (668, 441) — 메인홀 글자 아래라 실측 그대로 |
| 팸플릿 `pamphlet` | (−671, 2913) | (679, 370) | (679, 418) |

- 위치판(`PinLabelPlate`·`PinLabel`)이 평면도 폭(`PlanAndLabels` 1510)을 넘으면 코드가 핀 끝을 축으로 뒤집어 핀 왼쪽에 둔다(아트에 없어 우리가 정함). 1층 두 물체는 해당 없음.

## 평면도와 월드 (2026-12-16 실측)
핀 자리를 다시 잴 때 쓴다. 값은 평면도 그림 픽셀(= `PlanAndLabels` 안 좌표)이다.

- `Floor_1F`는 1층 맵(`Game/Content/Maps/L_1F_Exhibition.level.json`)의 방 영역 14개를 그대로 그린 그림이다.
- 축척 **0.2106 px/cm**(1px ≈ 4.75cm), 가로·세로 같다. 평면도 오른쪽 = 월드 +z, 아래 = 월드 +x.
  - `px = 360 + (z − 1398) × 0.2106`
  - `py = 22 + (x + 2322) × 0.2106`
  - 잰 방법: 그림의 벽 픽셀 줄(가로 254·360·992·1097·1202·1360, 세로 22·181·233·443·601)과 방 영역 경계(z 898·1398·4398·4898·5398·6148, x −2322·−1572·−1322·−322·428)를 맞춤. 오차 1px 안.
  - 예외: 수장고 왼쪽 끝만 그림이 약 300cm 짧다(월드 z 94 → 그림은 z 398쯤).
- 핀 그림(`Pin` 35×43)의 끝은 그림 아래 가운데(17.5, 43)다. 핀 끝을 (px, py)에 두려면 `CurrentLocation`을 (px − 17.5, py − 43)에 둔다.
- 지도 물체 자리(월드 → 평면도, 대략): 안내판 `L1:map_stand` (−498, 2772) → (649, 406), 팸플릿 `pamphlet` (−671, 2913) → (679, 370). 안내판은 glTF 묶음 `LV01 12-10 | Display_Cases_and_Props`(32, 0, 108, 180° 회전) 안의 `BD12 | SM_Map_Stand`(529.8, 0, −2664.3)로 계산했다.
- `Map_Prototype`의 1층은 배치가 달라 이 식이 맞지 않는다.
