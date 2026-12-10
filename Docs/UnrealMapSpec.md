# 언리얼 기준 맵 규격 (L_1F_Exhibition / L_B1F_Factory)

기준: `D:\D_Download\Game_B1` 언리얼 5.8 프로젝트의 `Content/Horror/Maps/L_1F_Exhibition.umap`(2026-12-04)와 `L_B1F_Factory.umap`(2026-12-10). 2026-12-10에 UE 5.8 커맨드릿(PythonScriptPlugin)으로 두 레벨을 열어 액터 목록·경계·T3D를 추출해 측정했다. 언리얼 에셋은 수정하지 않았다.

자체 엔진은 이 문서를 기준으로 `Map_Prototype` 한 장에 있는 1F와 B1F를 두 맵으로 나눈다.

| 언리얼 레벨 | 자체 엔진 맵(안) | 범위 |
| --- | --- | --- |
| `L_1F_Exhibition` | `Game/Content/Maps/L_1F_Exhibition.level.json` | 1F 전시관. 시작부터 지하실 계단까지 |
| `L_B1F_Factory` | `Game/Content/Maps/L_B1F_Factory.level.json` | B1F LV02. 계단 도착부터 화물엘베 탈출까지 |

## 1. 좌표 변환

두 엔진 모두 왼손 좌표계이고 1 unit = 1 cm다. 축 이름만 다르다.

| 의미 | 언리얼 | 자체 엔진 |
| --- | --- | --- |
| 앞 | +X | +Z |
| 오른쪽 | +Y | +X |
| 위 | +Z | +Y |

- 위치: `엔진(x, y, z) = 언리얼(Y, Z, X)`
- 크기: `엔진 scale(x, y, z) = 언리얼 scale(Y, Z, X)`
- 회전: 언리얼 Yaw(위축 기준, +X→+Y)는 엔진 yaw(+Z→+X)와 같은 방향·같은 값이다. Pitch/Roll은 축 교체에 맞춰 변환한다(두 레벨의 배치 액터는 거의 모두 Yaw만 쓴다).
- 각 맵은 언리얼 레벨과 같은 원점을 쓴다. B1F를 1F 아래로 내려 붙이지 않는다.

## 2. 1F (`L_1F_Exhibition`)

| 항목 | 값 (언리얼 좌표, cm) |
| --- | --- |
| 바닥 | Z 0 (슬래브 -20~0) |
| 천장 | Z 640~660, 하나의 판 (X -40~7980, Y -580~3350) |
| 층고 | 640 |
| 전체 바닥 범위 | X 0~7920, Y -550~3300 (약 79 m × 38.5 m) |
| 외벽·내벽 | 두께 20, 높이 640 (일부 10·14 두께 하부벽, 높이 110·320·440 장식벽) |
| 파티션 | 태그 `Partition` 24개. 소리 통과·이동 막음 |
| 일반 문 | 폭 240, 높이 320 (`HorrorDoor`, 위치 = 문틈 바닥 중앙, 액터 X = 문 법선) |
| 캐비닛 통로(플레이어 전용) | 폭 140, 높이 300 + `NavModifierVolume`으로 크리처 길찾기 제외 |
| 은신 테이블 | 약 180 × 230 × 120 |
| 지하실 계단 | `StairsDown_B1F` X 6560~6880, Y 2613~3156, Z 0 → -330. 아래 착지판 `B1F_Landing` Z -330 |
| 1F 출구 | `ExitZone` "Exit_지하실계단" 중심 (6720, 3010, -260), 반폭 120 |
| 플레이어 시작 | (600, 3030, 92) Yaw 0, 수장고 |
| 크리처 | `AnimatronicBear` 1, 순찰 지점 `TargetPoint` 85 (폴더 `1F/Monster`) |

방 바닥(폴더 `1F/Floor`, 이름 `Floor_<방>_n`, 단위 cm):

| 방 | X | Y |
| --- | --- | --- |
| 수장고 | 0~1200 | 2480~3300 |
| 좌측계단실 | 600~1200 | 1100~1930 |
| 직원통로(서) | 600~1200 | 1930~2480 |
| 여자화장실 | 1200~2100 | 280~1100 |
| 남자화장실 | 2100~3000 | 280~1100 |
| 메인홀 | 1200~5100 / 1200~5700 / 3000~5700 | 1100~1650 / 1650~2480 / 2480~3300 |
| 포토존 | 1200~3000 | 2480~3300 |
| 특별 전시실 | 3000~5700 / 3000~5100 | -550~830 / 830~1100 |
| 엘레베이터 | 5100~5700 | 830~1650 |
| 기념품전시관 | 5700~6420 / 5700~7020 / 5700~6420 | 280~1380 / 1380~2060 / 2060~3300 |
| 고객 휴게실 | 6420~7320 | 280~1380 |
| 직원통로(동) | 6420~7020 | 2060~2480 |
| 우측계단실 | 6420~7020 | 2480~3300 (가운데 6560~6880은 계단 개구부) |
| 직원 휴게실 | 7020~7920 | 1380~2480 |

## 3. B1F (`L_B1F_Factory`)

B1F는 상층부(U)와 하층부(L) 두 단으로 된 한 맵이다. 메인 홀은 두 단을 터서 통창으로 내려다본다.

| 항목 | 값 (언리얼 좌표, cm) |
| --- | --- |
| 하층 바닥 | Z 0 (슬래브 -20~0) |
| 하층 방 천장 | Z 640~660 → 층고 640 |
| 메인 홀·샤프트 천장 | Z 1100~1120 → 높이 1100 (상·하층 관통) |
| 상층 바닥 | Z 700 (슬래브 640~700, 아래 판 `Under_U_*` 640~680) |
| 상층 복도·계단 천장 | Z 1100~1120 → 상층 높이 400 |
| 직원용 화물엘베 천장 | Z 1000~1020 → 높이 300 |
| 전체 범위 | X -3330~1450, Y -4500~2400 |
| 벽 | 두께 20 (일부 28). 높이 640(하층 방), 400(상층, 바닥 700부터), 1100(관통 벽) |
| 일반 문 | 폭 240~300, 높이 300~320 |
| 플레이어 전용 통로 | 폭 140, 높이 200, `bPlayerOnly` + `NavModifierVolume` |
| 방화 셔터 | `HorrorShutter` 폭 340, 높이 340(시각 높이 680까지), 3개 |
| 은신 책상 | 약 360 × 210 × 120 |
| 컨베이어 A | 경로 (-2830, 840, 708) → (-2830, 300, 708) → (-2830, -2700, 85) → (-2830, -3700, 85), 폭 240 |
| 플레이어 시작 | (-150, 1380, 792) Yaw -90, 상층 `U_계단` |
| B1F 출구 | `ExitZone` "Exit_지하대형창고" 중심 (-1950, 1950, 800), 반폭 (600, 300, 200), 직원용 화물엘베 안 |
| 크리처 | `AnimatronicBear` 1(하층), 순찰 지점 `TargetPoint` 12 + 기타 |

방 바닥(폴더 `B1F/Floor`, 접두 `U_` 상층, `L_` 하층):

| 방 | 단 | X | Y |
| --- | --- | --- | --- |
| 계단 | U (Z 700) | -600~300 | 900~1800 |
| 복도 | U | -2700~1450 | 200~900 |
| 직원용 화물엘베 | U | -2700~-1200 | 900~2400 |
| 급식엘베 | U | -3330~-2685 | 330~930 |
| 메인 홀 | L (Z 0) | -2700~1450 | -2250~210 |
| 경비실(시큐리티실) | L | -2700~-1800 | -480~270 |
| 안전 구역 | L | -2700~-2100 | -2265~-1365 |
| 인형창고 | L | -2700~-2100 | -3900~-2250 |
| 제어실-방향 전환 | L | -2100~-600 (+ -601~-319) | -3900~-2250 |
| 진열대 창고 | L | -600~50 | -3171~-2139 |
| 동력제어실-On/off | L | 50~1450 (+ -319~119) | -3900~-2250 |
| 벨트 샤프트 | L~U | -3300~-2700 | -4500~300 |

## 4. 1F ↔ B1F 연결 규칙

- 언리얼에서는 두 레벨이 따로 있다. 1F는 계단을 330 cm 내려간 `ExitZone`에서 끝나고, B1F는 상층 `U_계단`의 `PlayerStart`(바닥 Z 700)에서 시작한다.
- 자체 엔진도 같은 방식으로 맵을 바꾼다. 1F 계단 출구 트리거에 들어가면 B1F 맵을 열고 B1F 시작 위치에 플레이어를 둔다. B1F에서 1F로 돌아가는 길은 없다(기획서 6.2).
- 층별 스티치는 맵마다 하나씩 배치한다. 계단을 통한 층 이동은 맵 전환이 대신한다.
- `PrototypeTypes::floorHeights`는 맵마다 따로 둔다. 1F `{0}`, B1F `{0, 700}`(하층·상층). 현재 값 `{0, 640}`은 한 맵에 두 층을 쌓은 구성의 값이다.

## 5. 배치 규칙 (언리얼 태그 → 자체 엔진)

| 언리얼 | 의미 | 자체 엔진 대응 |
| --- | --- | --- |
| 태그 `SoundBlock` | 소리를 막는 벽 | `Kit/Wall` (일반 벽) |
| 태그 `Partition` | 이동은 막고 소리는 통과 | 파티션 벽(`soundPassThrough`) |
| 태그 `HL=<이름>` | 스크립트가 찾는 레벨 이름 | `designID` / 이름 |
| 태그 `Zone=<방>` | 방 소속 | 폴더 / Room Area |
| 태그 `Light=<그룹>` | 조명 명령 그룹 (`조명 | 태그 | 켜기/끄기/깜빡임 | 색`) | 조명 그룹 키 |
| `HorrorDoor` (`bPlayerOnly`, `bCurtain`, `InitialState`) | 문·커튼·전용 통로 | `Kit/Door`, `Kit/Crawl Passage` |
| `HorrorShutter` | 방화 셔터 | `Kit/Shutter` |
| `HideSpot` + `TableParts` | 은신 테이블 | `Kit/Hiding Spot` |
| `HorrorTrigger` (`TriggerName`, `Script`, `bOnce`) | 트리거와 스크립트 | `Kit/Trigger` + 시나리오 |
| `HorrorItem` (`ItemKey`) | 손에 드는 아이템 | `Kit/Pickup` / `Kit/Lure` |
| `HorrorReadable` | 읽을거리 | 팸플릿·벽보 프리팹 |
| `HorrorLever` (`Signal`) | 레버·카드 | 레버·카드 프리팹 |
| `HorrorConsole` (`Type`) | 발전기·컨베이어·보안·연결부·카드리더 | 퍼즐 프리팹 |
| `HorrorConveyor` (`Path`, `Width`) | 컨베이어 벨트 | `Kit/Conveyor` |
| `TargetPoint` + `AnimatronicBear.PatrolPoints` | 순찰 경로 | `Kit/Patrol Route` |
| `ExitZone` | 맵 끝 | 맵 전환 / 챕터 종료 |
| `NavModifierVolume` | 크리처 길찾기 제외 | 크리처 통행 불가 표시 |

## 6. 현재 자체 엔진과의 차이 (2026-12-10 `Map_Prototype`)

| 항목 | 현재 자체 엔진 | 언리얼 |
| --- | --- | --- |
| 맵 구성 | 한 맵. 1F 바닥 y 0, B1F 상층 y -640, 하층 y -1280 | 두 레벨, 각자 원점 |
| 1F 크기 | 약 3105 × 1485 (x -1552~1552, z -742~742) | 약 7920 × 3850 |
| B1F 크기 | x -924~4600, z -1650~850 | 약 4780 × 6900 |
| 방 비율 | HTML 배치도에서 옮긴 비율 | 위 표 |

방 이름과 배치 순서는 대체로 같지만 크기·비율이 달라, 위치를 비례 이동하는 것만으로는 맞지 않는다. 벽·바닥·천장은 언리얼 경계로 다시 만들고, 게임 오브젝트는 이름(`HL=` / designID)으로 짝지어 언리얼 위치로 옮긴다.

## 7. 변환 도구

| 파일 | 역할 |
| --- | --- |
| `Tools/AssetPipeline/Unreal/DumpUnrealLevel.py` | 언리얼 에디터 안에서 레벨 하나를 JSON으로 내보낸다(액터·태그·변환·경계·메시 로컬 경계·액터 속성). 레벨은 저장하지 않는다 |
| `Tools/AssetPipeline/Unreal/Data/*.json` | 위 덤프 결과. 2026-12-10 언리얼 레벨 기준 |
| `Tools/AssetPipeline/Unreal/ImportUnrealMaps.py` | 덤프와 `Map_Prototype`을 읽어 `L_1F_Exhibition.level.json`, `L_B1F_Factory.level.json`을 만든다. `Map_Prototype`은 읽기만 한다 |

언리얼 레벨이 바뀌면 덤프부터 다시 만든다(저장소 루트 기준, 레벨마다 한 번).

```powershell
& "D:/HDD_UnrealEngine/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "D:/D_Download/Game_B1/BabyDoll.uproject" -run=pythonscript -script="$PWD/Tools/AssetPipeline/Unreal/DumpUnrealLevel.py /Game/Horror/Maps/L_1F_Exhibition $PWD/Tools/AssetPipeline/Unreal/Data/L_1F_Exhibition.json" -EnablePlugins=PythonScriptPlugin -unattended -nosplash -nullrhi
```

```powershell
python Tools/AssetPipeline/Unreal/ImportUnrealMaps.py
```

변환 규칙:

- 언리얼 `StaticMeshActor` → 메시 로컬 경계와 회전으로 만든 상자. 태그 `SoundBlock` = `Kit/Wall`, `Partition` = 소리 통과 `Kit/Block`, 그 밖의 충돌 메시 = 소리 통과 `Kit/Block`(가구), 충돌 없는 메시 = 충돌 끈 `Kit/Block`. 바닥 폴더 = `Kit/Floor`, 천장 폴더 = `playCeiling` 천장. 은신 테이블 부품·벨트 위 인형 조각·`_mesh` 태그는 엔진 프리팹이 따로 그리므로 뺀다.
- 엔진 게임 오브젝트 → 같은 이름의 방 안 같은 비율 위치로 옮긴 뒤, 같은 이름의 언리얼 액터가 있으면 그 위치·회전으로 맞춘다. 문·통로·셔터는 언리얼 `Width`/`Height`로 크기를 바꾼다. 순찰 지점은 가장 가까운 언리얼 `TargetPoint`로 옮긴다.
- 1F 지하실 계단은 언리얼에서 메시 하나라서 12단(단 높이 27.5 cm, 캐릭터 단 오르기 28 cm 이하)으로 만든다. 계단 끝 `ExitZone`은 마커 `f1.exit`, B1F 화물엘베 `ExitZone`은 `b1.exit`, 컨베이어 경로 점은 `ue.belt.0~3`으로 둔다.
- B1F의 옛 엔딩 창고(카메라·조명·바닥)는 모양을 유지한 채 맵 동쪽 바깥(언리얼 X 5000 부근, 하층 바닥 520 cm 아래)으로 옮긴다.

## 8. 층별 맵 실행 규칙

맵 실행기(`PrototypeMapComponent`, 오브젝트 `Map session (1F|B1F)`)에 저장되는 값으로 층을 나눈다.

| 필드 | 1F | B1F | 합본 `Map_Prototype` |
|---|---|---|---|
| `startChapter` | 1 | 2 | 1 |
| `nextLevel` | `Game/Content/Maps/L_B1F_Factory.level.json` | (비움) | (비움) |
| `firstLevel` | (비움) | `Game/Content/Maps/L_1F_Exhibition.level.json` | (비움) |

- 1F: 계단 아래 `TRG01_12`(언리얼 `ExitZone`, 반경 120)가 `chapter|2`를 실행하면 텔레포트 대신 `nextLevel`을 불러온다. 챕터 출구 검사는 하지 않는다.
- B1F: 시작하자마자 챕터 2 준비(`b1.start`로 이동, 계단 셔터 닫기, `b1.patrol`, 지하 속도)를 한다. 다시 하기·리셋에서도 같다. 플레이어 시작점은 언리얼 `PlayerStart`(`b1.player.start`)다.
- 층별 맵에는 스티치가 하나만 있다(`stitch` 역할). 합본 맵만 두 번째 `stitchBasement`가 필요하다.
- 필수 앵커와 `StoryIDs` 경고는 맵의 챕터만 검사한다. B1F 맵에서는 모든 조명이 동력(`power`)을 따른다(합본 맵은 y < -900).
- 게임 실행기: 다음 층 맵으로 World를 바꾸고 타이틀 없이 바로 이어 하며, 도착 지점에서 체크포인트를 저장한다. 마지막으로 도착한 층을 `Binaries/BabyDollSave/current-map.txt`에 적어, 다음 실행에서 그 층의 타이틀(계속하기)로 시작한다. B1F 타이틀의 게임 시작·다시 하기는 1F(`firstLevel`)에서 새로 시작한다.
- 에디터 Play: 같은 방식으로 Play World만 바꾼다. Stop하면 처음 편집하던 맵으로 돌아간다. 에디터에서 B1F 맵만 열어 Play하면 B1F부터 테스트한다.
- 체크포인트 파일은 맵 내용 지문별(`map-prototype-<지문>.json`)이라 층마다 따로 저장된다.
- LAN 플레이는 층 전환을 아직 지원하지 않는다(호스트와 게스트가 같은 맵이어야 하며, 전환 시 동기화가 없다).

### 레벨 전환 (Kit/Level Transition)

- `Game/Content/Prefabs/Kit/Level Transition.prefab.json`: 엔진 `BoxColliderComponent` 트리거와 `LevelTransitionComponent`를 갖는다.
  - 콜라이더는 WorldDynamic 채널이고 Pawn에만 Overlap한다.
  - 컴포넌트 필드는 `targetLevel`(맵 경로), `arrivalID`(도착 designID, 비우면 그 맵의 시작), `fadeSeconds`이다.
- 플레이어 트리거 프로브(Pawn)가 박스에 겹치면 다음 순서로 진행한다.
  1. 입력이 멈추고 화면이 검게 페이드 아웃한다.
  2. 호스트(게임: GameStartApplication, 에디터 Play: LevelEditorApplication)가 맵을 바꾼다.
  3. 새 맵은 타이틀 없이 시작한다. 플레이어는 도착 지점의 위치와 방향에 서고, 화면이 0.8초 동안 페이드 인한다.
- Play 시작 검사: 대상 맵 파일이 없으면 Play를 막는다. 이 컴포넌트가 있으면 그 맵의 출구로 친다.
- 1F 배치: 변환기가 언리얼 ExitZone(계단 아래, 240×240×240) 자리에 놓는다. 조건 없이, 계단을 내려가 들어가면 이동한다.
- 트리거 단계 `level|맵|도착|초`(동작 "다른 맵으로 이동")도 같은 전환을 쓴다.
- 합쳐진 Map_Prototype은 여전히 `chapter|2`를 쓴다.

### 1F 계단 (걷는 면)

- 이동은 한 번에 25cm 넘게 높이가 바뀌면 막힌다. 언리얼 계단의 단 높이는 27.5cm이다.
- 그래서 계단 블록 12개는 막지 않는 장식(collision false)으로 둔다.
- 걷는 면은 아트 없는 Kit/Floor 경사 영역 `UE:1F/stairs/ramp`이다. yaw −90°이고, 1F 바닥(0)에서 착지(−320)까지 이어진다.
- Ground 영역은 이제 yaw를 90° 단위로 돌릴 수 있다. 돌리면 경사가 월드 x축을 따라간다(`GroundPatch::alongX`). 그 밖의 회전은 Play 시작 검사에서 막는다.
- 1F 맵·B1F 맵처럼 한 층만 있는 맵은 높이(y −100)로 오브젝트를 숨기지 않는다(`SplitFloorsByHeight`). 전에는 1F의 계단과 착지가 숨겨져 엔진 배경색(분홍)이 보였다.

## 9. 현재 상태 (2026-12-10)

- 시작 맵은 `L_1F_Exhibition`이다(`GameStartApplication`, `GameApplication`). `Map_Prototype`은 이를 쓰는 기존 테스트 때문에 남겨 두었다.
- 검증: `--game-start-test`가 1F 타이틀 → 시작 → 1F 걷기 → 계단 출구(`TRG01_12`) → B1F 도착(챕터 2, 타이틀 없음, `b1.start`) → B1F에서 걷기까지 통과한다. 에디터 Play의 층 전환(Play World 교체)은 빌드만 확인했고 자동 테스트는 없다. 합본 맵 흐름 테스트(`--level-scenario-flow-test`)는 84단계(power entrance)에서 잡히는데, 이번 변경 전 코드에서도 같은 곳에서 실패한다. `--play-map-test`로 B1F 맵 단독 Play와 걷기가 통과하고, 1F 맵은 Play 준비까지 통과한다(이 검사의 걷기 단계는 기상 연출 잠금 때문에 스토리 맵에서 원래 실패한다. `Map_Prototype`도 같다).
- 통로(기어가기): 진입·출구 지점은 기능 노드 기준 좌표다. 변환기는 노드 높이를 언리얼 Height/2로 바꿀 때 지점도 같이 옮겨 바닥에 둔다(전에는 바닥 50 cm 아래에 생겨 화장실 통로에서 바닥으로 빠졌다). 지나가는 방향은 노드 로컬 X(언리얼 문을 가로지름)로 맞춘다. 문·셔터 높이는 아래 바닥에 맞춘다(B1F 인형창고 통로 문은 언리얼에서 z 210에 떠 있다). 옛 맵에만 있던 B1F 네 번째 통로(`L2:cfjzi4gnmr9t4`, 제어실 문 안)는 뺐다. Play 시작 검사가 통로 양 끝이 바닥 위(±25 cm)인지 확인하고, `--game-start-test`가 모든 통로를 실제로 통과해 본다.
- 아트와 충돌: 충돌은 언리얼 레이아웃(벽·바닥·블록 상자)으로 만들고 아트는 각 조각의 `Art (replaceable)` 자식에만 둔다. 충돌 없는 배경 아트를 받으면 아트만 바꾸고 충돌 상자는 그대로 쓴다. 공간 규격이 바뀌면 언리얼 레벨을 고친 뒤 덤프와 변환기를 다시 돌린다.
- 변환기 보정: 1F 유리 엘리베이터(스티치 시작 위치)는 문 쪽이 뚫린 벽 4면, B1F 계단 메시(`StairsUp_1F`)는 충돌 없는 아트, 엔딩 바닥은 축 정렬.
- 방 비율로만 옮겨진 오브젝트(1F 플레이어 전용 통로·라디오·빈 박스, B1F 계단 문·동력제어실 문·진열대 창고 문·보안문 제어판·통창 등)와 B1F 신호 트리거 위치는 에디터에서 확인이 필요하다. 언리얼 V04 문서의 LV02 번호 개편과 트리거 내용은 반영하지 않았다.
