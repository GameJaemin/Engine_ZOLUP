# 콘텐츠 프리팹 목록과 사용법

기준: 2026-12-08의 `Game/Content/Prefabs` 실제 파일. 총 **116개**: Kit 29, Common 34, Characters 2, Level_1F 14, Level_B1F 35, 루트 2개다. 아래 경로는 이 폴더 기준이며 `.prefab.json` 확장자를 생략했다. [인수인계 본문](ContentProgrammerHandoff.md)과 함께 사용한다.

## 배치·수정·저장 공통 절차

1. Play를 Stop하고 Content Browser에서 프리팹을 Viewport로 드래그한다. **현재 배치는 드롭 지점이 아니라 월드 원점(0,0,0)에 생성된다.** 선택된 루트를 F로 찾고 Transform으로 옮긴다.
2. 맵에서 옮기고 돌릴 때는 프리팹 루트를 선택한다. 기능 값은 보통 `… · 기능` 자식의 콘텐츠 컴포넌트, 외형은 `Art … (replaceable)` 자식에서 수정한다. Floor·Trigger·Marker 등은 루트가 기능을 가진다.
3. 해당 배치에만 적용할 값은 맵 인스턴스에서 바꾼다. 같은 종류 전체의 기본값·구조는 Content Browser에서 프리팹을 더블클릭해 원본을 편집한다. 원본 수정이 기존 인스턴스의 오버라이드를 덮지는 않는다.
4. 연결된 세트는 부모 루트 전체를 Ctrl+D 또는 Ctrl+C/V로 복제한다. 문/열쇠·스위치/문·방/셔터/패널의 참조가 새 세트 안을 가리키는지 확인한다.
5. 맵 저장 → 재열기 → Play로 동작 확인 → Stop 후 편집 값 유지 확인. 원본을 바꿨다면 대표 인스턴스와 오버라이드가 있는 인스턴스를 모두 확인한다.

## Kit: 기본 부품 29개

기능을 조합하거나 새 변형을 만들 때 사용한다. 수치는 기본값일 뿐이며 실제 맵의 인스턴스 값이 우선한다.

| 프리팹 | 용도와 설정 방법 |
| --- | --- |
| `Kit/BabyDoll Game` | 새 독립 맵의 실행기. ContentMapComponent, GameRules, 카메라·스티치 리그·소리 링 등을 포함한다. 맵 실행기는 하나만 둔다. Player는 별도이며 Starter Set에 포함된다. |
| `Kit/Floor` | 보행 바닥. GroundContentComponent의 반 크기와 루트 높이를 실제 바닥에 맞춘다. |
| `Kit/Wall` | 벽 충돌. CollisionContentComponent의 halfExtents/collisionOffset으로 통과 공간을 맞춘다. |
| `Kit/Block` | 가구·기둥용 충돌 상자. 외형과 충돌 크기는 따로 확인한다. |
| `Kit/Door` | 문. 초기 잠금, 여는 열쇠 오브젝트, 해제 조건, 열림 회전/이동·시간을 설정한다. 키트 원본 기본 상태는 잠김이며 Common/Door는 열림 변형이다. |
| `Kit/Shutter` | 방화셔터. 소속 방과 파괴 시간을 정한다. 방과 묶을 때 ownerRoomObject 참조를 사용한다. |
| `Kit/Hiding Spot` | 은신처. 진입·숨기·탈출 마커와 방향 허용, 사용 횟수, 카메라를 설정한다. F8에서 출입 여유를 확인한다. |
| `Kit/Crawl Passage` | 기어가는 통로. entryPoint/exitPoint를 실제 입구·출구에 놓고 주변 충돌을 비운다. 통로 방향과 카메라는 Play에서 확인한다. |
| `Kit/Lure` | 소리 유인물. mechanismSeconds와 mechanismRadius로 지속 시간·유인 범위를 조정한다. |
| `Kit/Pickup` | 줍는 아이템. 열쇠 번호와 상호작용 반경을 설정한다. 문과 연결할 때는 문의 requiredKeyObject에 지정한다. |
| `Kit/Sign` | 읽는 표지판. 표지판 문구(triggerActions)를 수정한다. |
| `Kit/Glass Tile` | 밟으면 소리가 나는 유리. 영역·소리 설정을 조정한다. 시각용 Broken Glass Patch와 구분한다. |
| `Kit/Generator Puzzle` | 독립 발전기 퍼즐. 성공 횟수·허용 실수·추적/타이밍 값, 활성 조건과 완료 신호를 설정한다. 기본 완료 상태/성공 신호는 `$self.done`이다. |
| `Kit/Wiring Puzzle` | 독립 배선 퍼즐. 입력 칸·실수·제한 시간 등을 설정한다. 완료는 `$self.done`, 실패 신호는 `$self.alarm`이다. |
| `Kit/Security Panel` | 셔터 제어판. 감시 셔터 참조를 지정한다. 참조가 없는 기존 스토리 패널은 별도 스토리 진행 경로를 사용한다. |
| `Kit/Conveyor` | 두 끝 사이 탑승 이동. entryPoint/exitPoint와 이동 시간을 설정한다. 완료 상태는 `$self.done`이다. |
| `Kit/Breakable` | 부딪히면 깨지고 깨지기 전에는 길을 막는 소품. 자식 Break 소리 줄에서 소리·스티치 반응을 설정한다. |
| `Kit/Noise Prop` | 부딪힐 때마다 소리를 내는 소품. 소리 반경과 반응을 조절한다. |
| `Kit/Switch` | 상호작용으로 실행 단계를 발동하는 스위치. 기본 자막 단계를 필요한 동작으로 바꾼다. |
| `Kit/Checkpoint` | 진입 시 저장. 루트의 바닥 위치가 재시작 위치이므로 안전한 바닥에 놓는다. |
| `Kit/Room` | 논리적인 방 영역. 셔터 소속·방 단위 조명·playerInside/monsterInside 조건에 사용한다. 벽이나 바닥을 생성하지 않는다. |
| `Kit/Marker` | 이동·연출·시나리오가 찾는 위치. 필요한 ID와 위치를 지정하며 혼자서는 동작을 실행하지 않는다. |
| `Kit/Trigger` | 영역/이벤트 발동기와 실행 단계. F7로 영역·조건·실행을 확인한다. |
| `Kit/Player Start` | 게임 시작 위치. 루트를 바닥 기준으로 배치한다. Game 없는 아트 맵에서는 별도 WASD 걷기 모드도 제공한다. |
| `Kit/Enemy Start` | 적 시작 위치. 유효한 바닥·이동 공간을 확보한다. |
| `Kit/Patrol Route` | 자식 지점으로 순찰 경로를 편집한다. 에디터가 지점마다 핀 아이콘과 기둥(첫 지점 빨강, 나머지 주황), 경로 선을 그리며 Play에서는 그리지 않는다. |
| `Kit/Ambient Sound` | WAV 환경음 반복 재생. 음량·최소/최대 거리를 정한다. 스티치는 듣지 않는다. |
| `Kit/Sound Loop` | Marker 아래 Loop 소리 줄을 둔 게임 사운드. 효과음과 조건·반응을 수정한다. 소리 줄을 콘텐츠 부모 밖으로 떼지 않는다. |
| `Kit/Lamp` | PointLight + ProximityLight. 적 근접 시 깜빡임·소등을 설정한다. 켜진 밝기는 Base Intensity에서 정한다. |

## Common: 바로 사용하는 변형·세트 34개

키트를 중첩하고 값·연결을 설정한 프리팹이다. 새 콘텐츠 제작은 목적에 맞는 Common부터 선택하면 된다.

| 프리팹 | 포함 기능·기본값과 사용법 |
| --- | --- |
| `Common/Start/New Map Starter Set` | Game, Player, Player Start, 바닥 2000, Enemy Start, 순찰 경로. 빈 독립 테스트 맵에 한 번 배치해 시작한다. |
| `Common/Doors/Door` | 열림 상태의 문. 해당 인스턴스에서 잠금·열쇠·해제 조건을 정한다. |
| `Common/Doors/Door and Key` | 문과 열쇠가 연결된 세트. 열쇠만 원하는 위치로 옮기고 세트 전체를 복제한다. |
| `Common/Hiding/Table Hiding Spot` | 네 방향으로 출입하는 테이블. 공간에 맞춰 세 위치 마커를 조절한다. |
| `Common/Hiding/Cabinet Hiding Spot` | 앞쪽으로만 출입하는 캐비닛. 전용 은신 카메라 값이 있다. |
| `Common/Triggers/Door Switch` | 같은 세트의 문을 여는 스위치. 스위치와 문을 각각 옮기되 부모 세트를 유지한다. |
| `Common/Triggers/Subtitle Trigger` | 들어가면 자막 표시. 자식 실행 단계의 text를 바꾸고 영역 크기를 맞춘다. |
| `Common/Triggers/Enemy Call Trigger` | 트리거 위치에서 반경 1500의 강제 소음으로 적 호출. 실제 적의 이동 경로를 확보한다. |
| `Common/Structure/Wall 100` | 길이 100, 높이 320 벽. |
| `Common/Structure/Wall 200` | 길이 200, 높이 320 벽. |
| `Common/Structure/Wall 400` | 길이 400, 높이 320 벽. 문 개구부는 별도 배치로 비운다. |
| `Common/Structure/Floor 200` | 200 정사각형 바닥. |
| `Common/Structure/Floor 400` | 400 정사각형 바닥. 이어 놓은 경계에서 보행을 확인한다. |
| `Common/Structure/Ramp` | 폭 200, 길이 400, +Z로 높이 100 상승. 현재 groundRise 판정은 회전을 무시하므로 방향을 회전해 바꿀 수 없다. |
| `Common/Structure/Stairs` | 경사로와 같은 크기의 5단 계단. order가 단 수이며 경사 판정의 방향 제한도 확인한다. |
| `Common/Structure/Low Furniture` | 낮은 가구 크기의 Block 변형. |
| `Common/Structure/Pillar` | 기둥 크기의 Block 변형. |
| `Common/Passages/Crawl Hole in Wall` | 통로 양옆에 벽 200을 놓은 세트. 양 끝의 바닥과 장애물을 확인한다. |
| `Common/Passages/Narrow Gap` | 벽 사이 폭 100 틈. 플레이어 통과와 적 이동을 따로 확인한다. |
| `Common/Items/Small Key` | 상호작용 반경 90의 열쇠. 원하는 문의 여는 열쇠 참조에 연결한다. |
| `Common/Items/Short Lure` | 지속 5초, 반경 1200 유인물. |
| `Common/Items/Long Lure` | 지속 12초, 반경 2500 유인물. |
| `Common/Items/Windup Duck` | 아트팀 태엽 오리(RenderMap 원본) 모델을 붙인 유인 오리. `Windup Duck · 기능`의 `오리 /` 칸으로 소리 시작·끝, 거리, 범위, 속도, 소리 간격을 조정하고, `Sound Wav`·`Sound Volume`으로 소리를 교체한다(비우면 공용 `lure_tick`). 모델은 `Art (replaceable)` 아래에서 교체한다. 예전 `Windup_Duck_*_Selectable` 세 프리팹을 대신한다. |
| `Common/Props/Breakable Vase` | 깨지는 꽃병. 깨지기 전 충돌과 파괴 후 통과를 확인한다. |
| `Common/Props/Breakable Crate` | 깨지는 상자. |
| `Common/Props/Squeaky Board` | 밟으면 소리가 나는 판자. |
| `Common/Signs/Warning Sign` | 경고 문구 표지. 표지판 문구를 바꾼다. |
| `Common/Signs/Direction Sign` | 방향 문구 표지. 표지판 문구를 바꾼다. |
| `Common/Puzzles/Easy Generator` | 성공 3회, 허용 실수 값 5의 발전기. 기본 스토리 전원 플래그에 의존하지 않는다. |
| `Common/Puzzles/Hard Wiring` | 입력 8칸, 허용 실수 값 2의 배선. 완료/실패를 필요한 트리거에 연결한다. |
| `Common/Rooms/Room with Shutter and Panel` | Room + Shutter + Security Panel의 연결 세트. 여러 세트를 놓아도 각 패널은 자기 셔터를 제어한다. 방 영역 자체는 건축물이 아니다. |
| `Common/Conveyors/Conveyor 200` | 길이 200, 길이 100당 1초 기준 이동. |
| `Common/Conveyors/Conveyor 800` | 길이 800. 출입 지점과 주변 바닥을 맞춘다. |
| `Common/Sounds/Radio Static Loop` | 라디오 잡음 효과음을 사용하는 게임 사운드 Loop. |
| `Common/Sounds/Loud Breakable` | 반경 2500에서 스티치가 듣고 쫓아오는 파괴 소품. |

## Characters: 캐릭터 2개

| 프리팹 | 사용법 |
| --- | --- |
| `Characters/Player` | 배치형 플레이어와 ThirdPersonCameraComponent. GameRig의 player 역할을 유지한다. 카메라 값은 맵 GameRules보다 우선한다. Starter Set에 이미 있으므로 추가 중복 배치하지 않는다. 현재 Characters.json의 Doll 모델과 손 앵커는 Play에서 추가 연결될 수 있다. |
| `Characters/Stitch` | 스티치 리그. GameRig의 stitch 역할과 코드가 찾는 부품 이름을 유지한다. BabyDoll Game에도 stitch 리그가 있으므로 독립 맵에 두 개를 무작정 함께 놓지 않는다. 현재 런타임은 단일 NPC 제어다. |

## Level_1F: 1층 전용 14개

기존 맵에서 추출한 기본값이다. **기존 인스턴스의 designID·role·스토리 연결이 실제 동작을 결정한다.** 새 맵에서 범용 기능이 필요하면 Kit/Common을 우선 사용하고, 아래 자산을 복사했다는 이유만으로 원래 스토리가 생긴다고 가정하지 않는다.

| 프리팹 | 용도·재사용 시 확인 |
| --- | --- |
| `Level_1F/Staff Card` | 임시 직원 카드. 기존 직원 출입문과 카드 처리 연결을 유지한다. |
| `Level_1F/Pamphlet` | 읽는 팸플릿. 읽기 종료 이벤트와 원본 진행 연결 확인. |
| `Level_1F/Inner Door Lever` | 안쪽 문 손잡이. 대상 문과 스토리 동작 확인. |
| `Level_1F/Radio` | 소리·스토리용 라디오. 자식 소리 줄과 파괴/진행 연결 확인. |
| `Level_1F/Curtain` | 포토존 커튼. 시작 통과 공간과 가림 연출 확인. |
| `Level_1F/One-way Partition` | 전시실→메인홀 일방통행. 원본 통과 규칙과 방향 확인. |
| `Level_1F/Door Frame Sign` | 문틀 위 행선 표지 아트. |
| `Level_1F/Landmark Sign` | 방 랜드마크 표지 아트. |
| `Level_1F/Broken Glass Patch` | 유리 조각 표시 아트. 밟기 판정은 Glass Tile 등 기능이 필요하다. |
| `Level_1F/Museum Ceiling` | Play에서 보이는 1층 천장. |
| `Level_1F/Radio Set Art` | 라디오 모양 아트. 게임 라디오 기능은 Radio와 구분한다. |
| `Level_1F/Furniture Barricade` | 바리케이드 소품. 실제 길막 충돌도 확인한다. |
| `Level_1F/Empty Doll Box` | 인형 빈 상자 소품. |
| `Level_1F/Instruction Manual` | 사용설명서 소품. 읽기 기능이 필요한지 별도 확인한다. |

## Level_B1F: 지하·시나리오·아트 35개

폴더 이름이 지하여도 기존 1층의 Room/Light/Sign이 이 프리팹을 함께 사용한다. 원본을 바꾸기 전에 전체 사용처를 확인한다. 아래 role은 시나리오 의미이며 단순 표시 이름과 다르다.

| 프리팹 | 역할·사용 시 확인 |
| --- | --- |
| `Level_B1F/Master Card Key` | card2: 마스터 카드 권한과 진행 연결. |
| `Level_B1F/Cargo Card Reader` | cargo: 화물 카드 리더. 카드·전원·거리/유지 시간 조건 확인. |
| `Level_B1F/Connector Slot` | slot: 전선 연결부. 커넥터·시설 전원 연결 확인. |
| `Level_B1F/Wall Map` | map: 지도 표시/닫기 동작. |
| `Level_B1F/Notice Board` | sign: 안내수칙·장치 사용법. 각 인스턴스 문구 확인. |
| `Level_B1F/Room Area` | room: 시나리오 방 영역. 실제 방 ID와 범위를 유지한다. |
| `Level_B1F/Chapter Exit` | marker: 시나리오 제어 출구. 단독 배치로 챕터가 전환되지 않는다. |
| `Level_B1F/Belt Doll Part` | beltPart: 벨트 위 인형 조각 연출. |
| `Level_B1F/State Sign` | stateVisual: 상태별 표시. 인스턴스 조건/ID 확인. |
| `Level_B1F/Fire Shutter Art` | stateVisual: 내려온 셔터 시각화. 셔터 게임 기능과 구분한다. |
| `Level_B1F/Room Light` | light: 방 조명. Light/ProximityLight 설정과 방 연결 확인. |
| `Level_B1F/Belt Warning Light` | beltAlarm: 벨트 경고등. 진행 상태 연결 확인. |
| `Level_B1F/Ending Reveal Light` | endingLight: 엔딩 창고 조명. |
| `Level_B1F/Status Light` | 발전기·보안·전원 표시등. role이 인스턴스마다 다르므로 원본 값만 보고 판단하지 않는다. |
| `Level_B1F/Belt Error Tower` | marker: 상행 오류 위치 1~5. 순서와 ID 확인. |
| `Level_B1F/Red Warning Lamp` | marker: 비상·보안·경고 위치. |
| `Level_B1F/Belt Segment Art` | 벨트 구간 아트. |
| `Level_B1F/Conveyor Slope` | 경사 벨트 아트. 게임 이동 장치와 구분한다. |
| `Level_B1F/Alarm Tower Art` | 경보탑 아트. |
| `Level_B1F/Ending Creature Placeholder` | 엔딩 군중 임시 아트. 다중 NPC AI가 아니다. |
| `Level_B1F/Severed Head` | 잘린 머리 교체용 아트. |
| `Level_B1F/Shutter Door Frame` | 셔터 레일·문틀 아트. |
| `Level_B1F/Room Name Sign` | 방 이름 표지 아트. |
| `Level_B1F/Industrial Perimeter Art` | 지하 외곽 아트. |
| `Level_B1F/Security Desk Art` | 보안 카운터 아트. |
| `Level_B1F/Cargo Elevator Lamp` | 화물엘베 표시등 아트. |
| `Level_B1F/Kitchen Lift` | 벨트 시작 급식엘베 아트. |
| `Level_B1F/Wire Bulb` | 철망 전구 아트. |
| `Level_B1F/Thick Cable` | 전선 아트. |
| `Level_B1F/Broken Shelf` | 진열대 아트. |
| `Level_B1F/CCTV Monitor` | CCTV 모니터 아트. 화면 출력은 별도 연결을 확인한다. |
| `Level_B1F/Work Light` | 작업등 아트. |
| `Level_B1F/Belt Opening Wall` | 벨트 벽 개구부 아트. 실제 충돌 공간 확인. |
| `Level_B1F/Industrial Ceiling` | Play에서 보이는 지하 천장. |
| `Level_B1F/Cargo Elevator Indicator` | 화물엘베 표시 조명. 시나리오 상태 연결 확인. |

## 루트의 빈 프리팹 2개

`Empty Object`, `Empty Object12`는 RenderMap에서 참조하는 빈 오브젝트 프리팹이다. 이름이 임시로 보여도 사용처를 확인하기 전에는 이동·삭제하지 않는다.

## 프리팹 제작·유지보수

- **새 세트 만들기:** 편집 맵에 빈 부모를 만들고 필요한 Kit/Common 인스턴스를 자식으로 묶는다. 연결 대상을 선택기로 지정하고 복제 두 세트에서 연결 독립성을 확인한다. Hierarchy의 프리팹 만들기 또는 오브젝트를 Content Browser 폴더로 드래그해 `.prefab.json`으로 저장한다. 맵도 저장한다.
- **중첩 제한:** 기존 프리팹 인스턴스 내부에 새 자식을 추가한 상태는 프리팹 저장에 제한이 있다. 새 단계·소리 줄이 필요하면 키트 원본에 미리 두고 변형에서는 값을 바꾼다. 부모 세트 아래에 여러 인스턴스를 묶는 방식과 구분한다.
- **아트 교체:** 원본 Art 자식 메시·재질을 수정한다. 기존 맵의 블록아웃 오버라이드를 없애려면 기능 컴포넌트의 **아트를 프리팹 원본으로 (이 인스턴스/같은 프리팹 전체)**를 사용하고 맵을 저장한다. 이 기능은 Art의 Transform도 원본으로 되돌리므로 결과를 확인한다.
- **기능 유지:** `아트 교체` 경로 입력으로 glTF/프리팹 외형을 교체할 수 있다. 게임 기능·위치 마커·실행 단계·소리 줄을 아트로 오인해 지우지 않는다. `GameRigComponent.role`과 코드가 이름으로 찾는 리그 자식 이름도 유지한다.
- **생성 명령:** `--export-content-prefabs`는 Kit 등의 내보내기, `--export-kit-variants`는 Common 재생성이다. 읽기 전용 검사가 아니며 파일을 쓴다. 일반 배치·수치 수정에는 실행할 필요가 없다. 맵이 사용하는 키트는 `[KEEP]`으로 보존될 수 있으므로 새 필드가 실제 원본에 들어갔는지 확인한다.
- **마이그레이션 명령:** `--prefabize-1f`, `--prefabize-b1f`, `--prefabize-rest`는 기존 Map_Prototype을 인스턴스로 바꾼 도구다. 신규 배치 방법이 아니며 일반 작업에서 반복 실행하지 않는다. 원본 내부 ObjectID를 재발급하면 맵의 오버라이드 target이 끊길 수 있다.

전체 목록은 파일 존재 기준이다. 이번 보완에서는 `--component-map-test`로 Kit/Common·Starter Set의 실제 Play 동작을 검증하고, 기존 맵은 통합·트리거·은신·연속 진행 검사로 확인했다. Level 전용 아트 49종의 외형과 모든 인스턴스를 개별 손조작으로 검수한 것은 아니다. 정확한 실행 범위는 [검증 기록](ContentHandoffValidation.md), 런타임 세부 동작은 [BabyDoll README](../Game/Source/BabyDoll/README.md), 구조·아트 교체는 [기존 프리팹 안내](../Game/Content/Prefabs/README.md)를 참고한다.
