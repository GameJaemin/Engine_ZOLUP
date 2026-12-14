# 프리팹 안내

신규 콘텐츠 프로그래머는 [전체 116개 프리팹 목록과 사용법](../../../Docs/ContentPrefabCatalog.md), [콘텐츠 개발 인수인계](../../../Docs/ContentProgrammerHandoff.md)를 함께 확인한다.

에디터 Content Browser의 `Prefabs` 폴더 구성이다. 맵에 놓인 오브젝트는 거의 모두 아래 프리팹의 인스턴스다.
프리팹을 고치면 그 프리팹을 쓰는 모든 인스턴스에 반영된다. 단, 인스턴스에서 따로 바꾼 값(오버라이드)은 인스턴스 값이 이긴다.

| 폴더 | 무엇 | 누가 주로 고치나 |
|---|---|---|
| `Kit/` | 기본 부품. 기능 하나씩(문, 은신처, 바닥, 벽, 트리거…) | 프로그래밍 (구조), 기획 (기본값) |
| `Common/` | 자주 쓰는 조합. 키트를 중첩하고 값만 바꾼 변형 | 기획 |
| `Characters/` | 플레이어(Player), 스티치(Stitch) | 기획 (카메라·수치), 아트 (메시) |
| `Level_1F/` | 1층에만 있는 소품 | 기획, 아트 |
| `Level_B1F/` | 지하 1층에만 있는 소품, 조명, 연출 아트 | 기획, 아트 |
| 루트의 `Empty Object*.prefab.json` | 아트 맵(RenderMap)이 쓰는 빈 오브젝트 | 아트. 옮기지 않는다 |

## 프리팹 하나의 모양

```
문 (루트, 바닥 높이)                 ← 맵에서 옮기고 돌리는 손잡이
└─ Door · 기능                       ← 기능 컴포넌트(DoorContentComponent 등). 기획 값은 여기
   └─ Art … (replaceable)            ← StaticMesh만 있다. 아트는 여기 메시만 바꾼다
```

- 바닥(Floor), 마커(Marker), 트리거(Trigger), 방 조명처럼 크기가 바닥에 붙지 않는 것은 루트가 곧 기능 오브젝트인 한 층짜리다.
- 은신처는 `· 기능` 아래에 진입·숨는·탈출 위치 오브젝트가 더 있다. 씬 뷰에서 끌어서 위치를 바꾼다.

## 아트 교체

1. 프리팹을 연다(더블클릭).
2. `Art … (replaceable)` 오브젝트의 StaticMesh에서 메시·재질을 바꾼다. 위치·크기는 이 오브젝트의 Transform으로 맞춘다.
3. 저장하면 모든 인스턴스가 바뀐다.

주의. 지금 맵의 벽·바닥·소품 대부분은 오브젝트마다 크기에 맞춰 구운 블록아웃 메시를 쓴다. 이 메시는 인스턴스마다 오버라이드로 들어 있어서, 프리팹 메시를 바꿔도 그대로는 따라가지 않는다.

진짜 아트로 바꾸는 순서:

1. 위 1~3번대로 프리팹의 Art 메시를 바꾸고 저장한다.
2. 맵에서 그 프리팹 인스턴스 하나를 고르고, `· 기능` 오브젝트(한 층짜리는 루트)의 기능 컴포넌트에서 체크한다.
   - **아트를 프리팹 원본으로 (같은 프리팹 전체)**: 그 프리팹 인스턴스 모두
   - **아트를 프리팹 원본으로 (이 인스턴스)**: 이 인스턴스 하나만
3. 맵을 저장한다. 메시 오버라이드가 사라져서, 다음부터는 프리팹 메시만 바꿔도 모든 인스턴스가 바뀐다.

이 버튼이 되돌리는 것: 메시, 재질, Art 오브젝트의 위치·회전·크기.
그대로 두는 것: 기능 값(잠금, 열쇠, 크기 halfExtents, 설계 ID 등), 인스턴스를 놓은 위치.

블록아웃 메시는 오브젝트마다 크기가 다르다. 아트가 없는 상태에서 누르면 모든 인스턴스가 같은 메시가 된다. 진짜 아트를 넣은 뒤에 누른다.

## Kit/

| 프리팹 | 기능 컴포넌트 | 쓰임 |
|---|---|---|
| BabyDoll Game | GameRules, 카메라, 스티치(Scissorman) 등 | 맵마다 하나. 게임 수치(GameRules) 편집 |
| Floor | GroundContent | 걷는 바닥 |
| Wall / Block | CollisionContent | 막는 벽, 덩어리 |
| Door | DoorContent | 문 (잠금, 열쇠 번호) |
| Shutter | ShutterContent | 셔터 (지하 방 문) |
| Hiding Spot | HidingContent | 숨는 곳 (책상, 캐비닛) |
| Crawl Passage | PassageContent | 플레이어만 지나가는 통로 |
| Lure | LureContent | 소리 인형, 라디오 (스티치 유인) |
| Pickup | PickupContent | 줍는 물건 (커넥터, 열쇠) |
| Sign | ReadableContent | 읽는 안내문 |
| Glass Tile | GlassContent | 밟으면 소리 나는 유리 |
| Generator Puzzle / Wiring Puzzle / Security Panel | 퍼즐 | 지하 발전기, 컨베이어 제어판, 보안문 제어판 |
| Conveyor | ConveyorContent | 컨베이어 벨트 |
| Breakable / Noise Prop / Switch / Checkpoint | 각 기능 | 부서지는 물건, 소리 나는 소품, 스위치, 체크포인트 |
| Room | AreaContent | 방 영역 (새 맵용) |
| Marker | MarkerContent | 시나리오가 찾는 위치 (스폰, 착지점 등) |
| Trigger | TriggerContent | 밟으면 실행되는 단계 |
| Level Transition | BoxCollider(엔진 트리거) + LevelTransition | 플레이어가 박스에 겹치면 화면이 어두워지고 다른 맵으로 이동. 이동할 맵 경로, 도착 지점 designID(비우면 그 맵의 시작), 페이드 초를 컴포넌트에 넣는다. 콜라이더는 WorldDynamic, Pawn에만 Overlap |
| Player Start / Enemy Start / Patrol Route | 시작 위치, 순찰 경로 | |
| Ambient Sound / Sound Loop | 소리 | |
| Lamp | PointLight + ProximityLight | 스티치가 오면 깜빡이다 꺼지는 조명. 아래 "스티치 근처 소등" |

## 스티치 근처 소등 (ProximityLightComponent)

조명 오브젝트에 `ProximityLightComponent`가 붙어 있으면 스티치가 가까이 올 때 `Flicker Time`초 깜빡이다 꺼지고, 멀어지면 다시 켜진다. 컴포넌트가 없는 조명은 반응하지 않는다(분위기용 보조광은 그대로 둔다).

- 놓는 법: `Kit/Lamp`를 놓고 `Art lamp (replaceable)` 메시만 바꾼다. 아트가 이미 넣은 조명이면 그 조명 오브젝트에 Add Component로 `ProximityLightComponent`만 붙인다. 프리팹 인스턴스가 아니어도 된다.
- Point Light, Spot Light 모두 된다. 컴포넌트는 Light와 같은 오브젝트에 붙인다.
- **Dark By**
  - `Radius`: 조명에서 `Dark Radius (cm)` 안, 같은 층에 스티치가 있으면 꺼진다. 벽 너머 옆방도 반경 안이면 꺼진다.
  - `Room`: 조명과 스티치가 같은 방 영역(Room Area)에 있으면 꺼진다. 방 크기와 상관없이 그 방 조명만 꺼진다. 조명이 어느 방에도 들어 있지 않으면 Radius로 판단한다.
  - 방은 Play 시작 때 조명 위치로 정한다: 바닥(방 영역 루트 높이)에서 위로 600cm 안, 가로·세로가 방 영역 안. 방이 겹치면 더 작은 방.
- **Switch Art Mesh**: 켜 두면 조명 오브젝트와 그 자식의 메시, 그리고 바로 위 부모 오브젝트 자신의 메시가 꺼질 때 `Art Off Material`로 바뀌고 켜질 때 아트 원래 재질로 돌아온다. 램프 메시 아래에 조명을 붙여도 된다. 비우면 `LampOff` 재질을 쓴다.
- `Base Intensity`가 켜진 밝기다(Light의 Intensity가 아니라 이 값을 쓴다).
- Play 로그 `[Lamps]`에 반응하는 조명 수, 방 기준 조명 수, 방 영역 수가 찍힌다.

## 소리 표시 (씬뷰)

소리 줄(`ObjectSoundEventComponent`)이나 Ambient Sound(`SoundEmitterContentComponent`)가 붙은 오브젝트는 씬뷰에 스피커 아이콘이 뜬다. 아이콘을 클릭하면 그 소리 오브젝트가 선택되고, 선택한 동안 아래 반경 원이 보인다(라이트 범위와 같은 방식).

- **빨간 원**: 스티치가 듣는 반경. 소리 줄의 `스티치가 듣는 반경 (cm)`. 스티치 반응이 Ignore이거나 `반경 무시`면 없다.
- **파란 원**: 플레이어에게 들리는 거리. 효과음 ID의 `Config/AudioCues.json` `maxDistanceCm`, Ambient Sound는 `maxDistance`. 2D 소리(방 공기음 등)와 최대 거리가 없는 소리는 없다.
- 원은 소리 오브젝트 높이의 수평면에 그린다. 값을 바꾸면 바로 따라간다.
- 원은 소리 줄 오브젝트 자체를 선택했을 때만 보인다. 부모(예: `Reception radio`)를 선택하면 보이지 않으니 아이콘이나 Hierarchy의 소리 줄을 선택한다. 여러 소리의 원을 함께 보려면 여러 개를 선택한다.
- 선택해도 원을 숨기려면 뷰포트 `Show` 팝업에서 `소리 반경`을 끈다. 아이콘은 남는다.
- 아이콘과 원은 소리 컴포넌트에 등록된 에디터 표시라서 컴포넌트를 따로 붙이지 않는다. 소리를 내지 않는다.
- 원은 에디터 선으로 그려서 맵 파일, Undo, Play에 들어가지 않는다. 벽이나 바닥에 가려지지 않고 항상 위에 보인다.

## Common/

키트를 중첩한 변형이다. `--export-kit-variants`로 다시 만든다.

- `Structure/` 바닥 200·400, 벽 100·200·400, 기둥, 경사로, 계단, 낮은 가구
- `Doors/` 문, 문+열쇠 세트
- `Hiding/` 테이블·캐비닛 은신처
- `Passages/` 벽 구멍, 좁은 틈
- `Items/` 짧은·긴 유인 인형, 작은 열쇠
- `Props/` 부서지는 상자·꽃병, 삐걱이는 판자
- `Puzzles/` 쉬운 발전기, 어려운 배선
- `Rooms/` 셔터와 제어판이 있는 방
- `Signs/` 방향·경고 표지
- `Sounds/` 큰 소리 나는 물건, 라디오 잡음 루프
- `Triggers/` 문 스위치, 적 호출, 자막 트리거
- `Conveyors/` 컨베이어 200·800
- `Start/` 새 맵 시작 세트

## Level_1F/

| 프리팹 | 맵 이름 | 역할 |
|---|---|---|
| Staff Card | 임시 직원 카드 | 직원 출입문 열쇠 |
| Pamphlet | 전시관 팸플릿 | 읽는 안내문 |
| Inner Door Lever | 판매점 쪽 문 손잡이 (안쪽) | 안쪽에서 문 열기 |
| Radio | Reception radio | 1층 소리 소품 |
| Curtain | 포토존 커튼 | 숨기·가리기 |
| One-way Partition | 일방통행 (전시실→메인홀) | 한쪽으로만 지나감 |
| Door Frame Sign | Door frame / destination sign | 문틀 위 행선 표지 (아트) |
| Landmark Sign | 수장고 / landmark 등 | 방 랜드마크 표지 (아트) |
| Broken Glass Patch | Broken glass patch (replaceable) | 깨진 유리 (SM_GlassShards_Only). 트리거 내장: 첫 밟음은 TRG01_08 돌파(TRG01_08 자체 진입 영역도 그대로 유지), 이후 밟을 때마다 그 유리 위치에 `glass_step` 소음. TRG01_08은 스티치를 바리케이드 앞에 두고 부순 뒤, 테이블을 부수고 실제로 밟은 유리 쪽으로 다가온다(스크립트의 `trigger` = 발동시킨 영역). 옮기거나 복사해도 그대로 동작한다. 크기를 바꿀 때는 기능의 halfExtents, 아트 scale(=2×반크기/63), 두 트리거의 halfExtents를 같이 맞춘다. 소리는 `Config/AudioCues.json`의 `glass_step` WAV를 교체한다 |
| Museum Ceiling | Museum ceiling (Play only) | 1층 천장, Play에서만 보임 |
| Radio Set Art | 라디오 | 라디오 모양 소품 (아트) |
| Furniture Barricade | 가구 바리케이드 | 막힌 통로 소품 |
| Empty Doll Box | 기믹용 인형 빈 박스 | 소품 |
| Instruction Manual | 사용설명서 | 소품 |

## Level_B1F/

`--prefabize-b1f`가 지하 1층 오브젝트에서 만들었다. 같은 종류의 첫 오브젝트가 프리팹 기본값이 되었고, 나머지는 값만 다른 인스턴스다.

기능이 있는 것 (시나리오가 role로 찾는다. role 값은 바꾸지 않는다):

| 프리팹 | 맵 이름 | role |
|---|---|---|
| Master Card Key | 마스터 카드키 (빨강) | card2 |
| Cargo Card Reader | 카드 리더기 | cargo |
| Connector Slot | 연결부 (끊어진 전선 사이) | slot |
| Wall Map | 지도 | map |
| Notice Board | 직원 안내수칙 벽보, 제어판 사용법 등 | sign |
| Room Area | 방 이름 (제어실, 복도…) | room |
| Chapter Exit | Scenario-controlled chapter exit | marker |
| Belt Doll Part | 인형 조각 (벨트 위) | beltPart |
| State Sign | belt.on / generator.off 등 상태 표지 | stateVisual |
| Fire Shutter Art | 셔터 내려옴 표시 | stateVisual |
| Room Light | 방 조명 (가까이 가면 켜짐) | light |
| Belt Warning Light | 벨트 경고등 | beltAlarm |
| Ending Reveal Light | 엔딩 창고 조명 | endingLight |
| Status Light | 발전기·제어판 경보등, 보안·전원 표시등 | generatorAlarm 등 (인스턴스마다 다름) |
| Belt Error Tower | 상행 오류 알림등 1~5 | marker |
| Red Warning Lamp | 붉은 비상등, 보안등, 경고등 | marker |

보기만 하는 아트 (교체 대상):

| 프리팹 | 맵 이름 |
|---|---|
| Belt Segment Art | Conveyor A replaceable belt segment |
| Conveyor Slope | 하행컨베이어A (경사) |
| Alarm Tower Art | Alarm tower 1~5 |
| Ending Creature Placeholder | Creature crowd placeholder |
| Severed Head | Severed head - replace art |
| Shutter Door Frame | shutter track / door frame |
| Room Name Sign | room sign |
| Industrial Perimeter Art | B1 high industrial perimeter |
| Security Desk Art | Security card counter |
| Cargo Elevator Lamp | 화물엘베 표시등 |
| Kitchen Lift | 급식엘베 (컨베이어 시작) |
| Wire Bulb | 철망 전구 |
| Thick Cable | 굵은 전선 |
| Broken Shelf | 망가진 진열대 |
| CCTV Monitor | CCTV 모니터 |
| Work Light | 작업등 |
| Belt Opening Wall | 컨베이어가 지나가는 벽 |
| Industrial Ceiling | B1 industrial ceiling (Play only) |
| Cargo Elevator Indicator | cargo.indicator (화물엘베 표시등 조명) |

1층과 지하 1층의 벽(Wall), 가구 덩어리(Block), 바닥(Floor), 문·셔터·퍼즐·은신처·유인물·트리거·마커, 플레이어·적 시작 위치, 순찰 경로는 `Kit/` 프리팹의 인스턴스다. 1층의 방 영역, 방 조명, 상태·방 이름 표지도 지하와 같은 `Level_B1F/` 프리팹(Room Area, Room Light …)을 쓴다.

## 맵에서 프리팹이 아닌 것

Map_Prototype에서 프리팹 인스턴스가 아닌 루트는 맵 전체 설정 10개뿐이다. 게임 코드가 role로 찾는 맵 설정이라 맵마다 하나씩 둔다.
세션 카메라(Map_Prototype session), 게임 설정 · 공통 수치, 에디터 조명(Play에서 꺼짐), 맵 환경광, 스티치 앞·근접 조명, Prototype camera, Gameplay hearing, Sound radius, Trigger probe.

`--prefabize-rest`가 이 10개를 뺀 나머지를 모두 인스턴스로 바꿨다. 이미 있는 프리팹은 다시 쓰지 않는다(다른 인스턴스는 프리팹과의 차이만 저장하기 때문이다). 바꾼 뒤 모든 콘텐츠 값과 모든 메시·조명·카메라 위치가 같은지 확인한 뒤에만 맵을 쓴다.
