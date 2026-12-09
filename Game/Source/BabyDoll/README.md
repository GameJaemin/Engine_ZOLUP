# BabyDoll 프로토타입

새 콘텐츠 프로그래머는 [개발 인수인계](../../../Docs/ContentProgrammerHandoff.md)에서 첫 실행, 구조, 제작 절차와 검증을 확인하고, [프리팹 전체 목록과 사용법](../../../Docs/ContentPrefabCatalog.md)에서 필요한 부품을 고른다.

[2026-12-08 실행 검증 기록](../../../Docs/ContentHandoffValidation.md): Debug/Release 빌드와 자동 검사 10개 통과. 시작 카메라 거리 및 RenderMap의 JSON 충돌 표식으로 인한 걷기 검사는 실패 상태다. 아래 과거 기록과 현재 결과를 구분한다.

최신 에디터에서 `Game/Content/Maps/Map_Prototype.level.json`을 열고 Play로 실행한다. 기본 실행도 에디터를 연다. 구형 `--contents` 장면, Gallery 데이터, 전용 콘텐츠 편집기와 변환 도구는 제거했다.

- [실행·편집·LAN·검증 명령](../../../Docs/MapPrototype.md)
- [v4 규칙과 에디터 도움 설정](../../../Docs/BabyDollV4Prototype.md)
- [빌드 설정](../../../Docs/BuildSetup.md)

`PrototypeMapComponent`는 에디터가 소유하는 Play World에 게임을 준비한다. `PrototypePlacementComponent`의 설정과 기본 Transform / Mesh / Material / Light 계층을 적용한다. `BabyDollApplication`, ContentSceneRuntime 및 게임 컴포넌트는 네이티브 맵이 사용하는 게임 규칙·조립·판정을 담당한다. 별도 콘텐츠 에디터나 독립 게임 World는 생성하지 않는다. 네이티브 맵에 없는 기본 배치는 비활성화한다.

v4는 1F/B1F 진행, 랜덤 열쇠·문, 특수 이동과 숨기, 사물 소리, 스티치 AI, 소지품·소모품, 체크포인트, CCTV, 심박·입력 도움을 지원한다. 도움 방식 A/B/C는 에디터에서 설정하며 기본값은 A다. 근접 조명·Jolt 프랍·게임 오디오와 공용 캐릭터 설정도 유지한다.

LAN은 호스트가 게임을 계산하고 참가자에게 v4 진행·사물·물리·카메라 상태와 소리 이벤트를 전송한다. 참가자는 상태 해시를 회신하며 호스트와 다른 맵·설정·빌드는 거절한다. 구형 LAN 입력 재실행은 사용하지 않는다. 두 PC에서 같은 맵을 Play하고 Controls / Settings의 Online co-op으로 연결한다. 호스트 입력은 S / T, 참가자 입력은 S 또는 Period / 마우스 시야다.

게임 자료는 `Game/Content/BabyDoll`의 Config, Geometry, Materials, Audio, 캐릭터와 셰이더를 사용한다. 맵 배치는 `Game/Content/Maps/Map_Prototype.level.json`만 읽으며 구형 Gallery 파일에 의존하지 않는다. 캐릭터·음원 출처는 각 에셋의 Source 문서와 저장소 라이선스 자료를 확인한다.

검사: `--babydoll-test`, `--prototype-map-test`, `--prototype-map-net-test`, `--lv01-editor-play-test`. 오디오 미리듣기는 `--babydoll-audio-test`를 사용한다. 네이티브 맵 검사는 실제 에디터 Play World와 렌더 출력을 사용한다. 상세 명령과 검증 범위는 맵 안내를 참고한다.

## 문서 기반 LV01 / LV02 (rulesVersion 5)

Play 전 편집 화면에는 `Editor graybox lighting (off in Play)`의 주변광·방향광과 벽/바닥/문/가구별 회색 재질을 사용한다. 이 Game 컴포넌트는 Play 복사본에서 편집 조명만 끄며 Stop 후 원래 편집 조명은 유지된다. 조명은 해당 오브젝트의 Light 컴포넌트, 회색 값은 `LevelDesign/Graybox*.material.json`에서 수정한다.

시작 조작: 에디터 Play → **준비됐어요 · 플레이 시작** → 약 9초 인트로가 끝나면 `S → . → S → .`를 번갈아 눌러 걷는다. 기본 협동 모드에서 `WASD`나 키를 계속 누르는 동작은 보행이 아니다. 한 명이 시험할 때는 **혼자 플레이 [ S / D ]**를 선택하고 S와 D를 번갈아 누른다. 상호작용은 협동 모드 T, 싱글 모드 마우스 오른쪽 버튼이다. 로컬 게임에서 Esc 설정 메뉴는 게임을 멈추지 않으므로 실제 일시정지는 에디터 Pause를 사용한다. 마우스 시야를 따라 이동하며 시작방 오른쪽 벽 뒤편의 열린 커튼으로 나간다.

현재 `Map_Prototype.level.json`에는 제공받은 두 levelmap의 방, 바닥, 벽과 문 개구부, 가구, 은신처, 소모품, 패널 위치를 가져왔다. 1층 기획서와 B1F 상세 기획서를 기준으로 TRG01_01~13, TRG02_01~11의 진행을 연결한다. source levelmap의 원본 사본과 가져오기 결과는 `Game/Content/BabyDoll/LevelDesign`에 보관한다. 원본 PDF/HTML을 수정하거나 실행 스크립트로 취급하지 않는다.

1층은 창고 인트로 → 포토존/방송 → 팸플릿과 엘리베이터 등장 → 라디오 공격 → 화장실 추격/문 닫기 분기와 10회 두드리기 → 캐비닛 통로 → 유리 소리/바리케이드와 지정 테이블 파괴 → 태엽 병아리 → 직원실 내부 레버/감금 → 임시 카드 사용/계단 순서다. 튜토리얼 테이블은 왼쪽에서 들어가 오른쪽으로 나온다.

B1F는 상부 복도/화물 엘리베이터 → 하행 벨트 → 하부 창고 → 커넥터로 시설 전원 복구 → 보안실 마스터 카드/원격 셔터 → 크리처 감금 → 발전기 마우스 추적+타이밍 5회 → 화물 전원 → 5가닥 배선/발 입력 → 상행 벨트의 경고등 5개/크리처 탑승 → 엘리베이터의 머리 절단/하강 → 창고 조명과 다수 크리처 공개 순서다. 시설 전원과 화물 전원, 일회용 임시 카드와 손을 차지하지 않는 마스터 카드 권한은 별도 상태다.

B1F 진행은 `BabyDoll_B1F_LV02_Play.html` 플레이 흐름을 따른다. 급식엘베 입구(`belt.top`)와 상자 계단 서쪽 끝(`belt.bottom`)의 halfExtents 범위로 걸어 들어가면 벨트에 탄다(상호작용도 가능). 화물엘베 리더기 확인과 보안문 제어판 학습은 선택 사항이다. 화면 왼쪽 위에 `LV02_01`~`LV02_23` 단계와 목표를 표시하고, 재시작 시 체크포인트 이름(시작/인형창고 도착/동력 복구/카드키 습득/크리처 감금/엘리베이터 전원/벨트 상행 전환)을 자막으로 보여 준다. 보안문 제어판은 제어실 북동쪽 구석으로 옮기되 플레이어 전용 통로 입구를 막지 않게 길이를 줄였고(상호작용 반경 90cm), 직원 안내수칙 벽보는 HTML 위치로 옮겼다.

### 기획 편집

에디터에서 맵을 열고 **Play를 멈춘 상태**에서 배치 루트를 선택한다. 이벤트 이름은 `TRG01_*`, `TRG02_*`이고, 얇은 사각형 자식 메시가 편집 화면에 범위를 표시한다. Play에서는 해당 자식을 포함한 트리거 루트만 숨긴다. Transform 위치/회전/Scale로 영역을 조절한다. `PrototypePlacementComponent.halfExtents`는 로컬 기준 **반 크기(cm)**다. Scale을 바꾸면 범위 표시도 함께 변하며, halfExtents만 바꾸면 표시 자식 크기도 함께 조절해야 한다. 이벤트 데이터는 배치 컴포넌트에 저장된다.

| 필드 | 편집 의미 |
| --- | --- |
| `designID` | 이벤트·카메라·사물 참조용 고유 ID. 표시 이름과 독립적이며 기존 ID를 유지한다. |
| `role` / `behavior` | 사물 역할 / 기존 은신·문·소모품·유리 소리 등의 컴포넌트 선택. `Mechanism`은 게임 전용 패널/권한 처리를 선택한다. |
| `triggerEvent` / `triggerTarget` | `start`, `enter`, `readClose`, `close`, `signal` / 발신 사물 ID 또는 신호 이름. |
| `triggerCondition` | 쉼표로 AND 결합. `!flag`는 부정, `chasing`은 추격 중, `monsterInside:roomID`는 실제 방 안 검사. 일반 문은 초기 상태인 `열림`, `닫힘`, `잠김`을 저장한다. |
| `triggerActions` / `triggerOnce` | 줄마다 명령 하나 / 재발동 허용 여부. `say\|문장`, `objective\|문장`, `flag\|이름\|1`, `wait\|초`, `shot\|대상ID\|초\|자막`, `spawn\|ID`, `move\|ID`, `attack\|ID`, `break\|ID`, `patrol\|ID,ID`, `noise\|ID\|반경`, `heart\|max`, `heart\|normal`, `checkpoint`, `chapter\|2`, `stage\|번호`, `roar`, `clear`를 사용한다. 이동은 실제 도착까지 후속 명령을 기다린다. |
| `mechanismSeconds` / `mechanismRadius` | 배선 퍼즐 제한 시간, 유인 장난감 지속 시간 / 소리 반경. |
| `entryPoint` / `hidePoint` / `exitPoint` | 루트 로컬 좌표의 상호작용·은신·탈출 위치. 방향 제한은 `hidingEntrySideOnly`와 `hidingExitMask`로 설정한다. 마스크 비트는 exitPoint 방향부터 시계 방향으로 1/2/4/8이다. |
| `collision` / `collisionOffset` | 아트와 독립적인 충돌 활성 여부 / 로컬 중심 보정. |

자막에 `|`나 줄바꿈을 삽입하면 명령 구분자로 해석되므로 사용하지 않는다. 중복 designID, 없는 대상, 알 수 없는 명령은 Play 초기화에서 오류로 검출한다. 인트로/벨트/엔딩 이동 및 문·패널의 의미는 게임 코드가 제공하고, 위치와 영역, 순서, 대기·카메라 시간은 맵 데이터로 조절한다. 새 상호작용 종류를 추가할 때만 게임 코드가 필요하다.

공통 수치는 Map_Prototype의 **게임 설정 · 공통 수치** 오브젝트에 있는 `GameRulesComponent`에서 변경한다. 값은 맵에 저장되고 Play를 다시 시작하면 적용된다. Inspector에는 `분류 / 이름` 형식으로 나온다.

- 맵 공통(36개): 달리기/최소 보행, 층별 배회·추격·조사 속도, 층별 포획 거리(`catchDistance1`/`catchDistance2`), 충돌 반지름, 경로 격자, 유인·벨트 속도, 경보 간격, 셔터 파괴 시간, 두드리기·사망 도움 기준, 카메라 거리와 밝기 등.
- `Config/Prototype.json`에서 옮겨 온 값(67개): **이동**(가속 시간, 걸음 박자, 삐끗, 기어가기), **심박**(BPM 4단계, 공포 반경·상승, 하강), **소리**(발소리·심장 소리 반경, 곡선 지수, 실수 소리 반경·추격 시작 거리), **적 움직임·행동**(가속, 회전, 포효·듣기·두리번·순찰 대기·수색 시간), **은신**(의심 반경·시간, 부수는 시간, 나오는 시간), **카메라**(감도, 화각, 반응), **후방 CCTV**, **잡힘 연출**. key는 JSON과 같다.

맵에 GameRules가 있으면 이 값이 `Prototype.json`보다 우선한다. JSON은 GameRules가 없는 맵(구형 테스트 맵 등)의 기본값이고, 새 GameRules의 초기값과 같다. 아래 JSON 항목은 에디터에 따로 두지 않는다: 다른 GameRules 값이 덮어쓰는 것(`maxSpeed`=달리기 속도, `patrolSpeed`/`chaseSpeed`/`suspiciousSpeed`=층별 속도, `catchDistance`, `playerRadius`, `minimumWalkSpeed`, `cameraDistance`, `runningCameraDistance`), 조명마다 따로 두는 것(`lamp*`: 배치한 조명의 `ProximityLightComponent`), 삭제된 기능(사다리·매달리기·`fallenTime`·`gripRecoverRate`), 아트·렌더 설정(인형 걸음 모양, `monsterVisualYawOffset`, `rearWidth`/`rearHeight`, `propDropHeight`, `playerHeight`).

Play 시작 때 값 사이의 관계를 검사한다. 심박은 평상시 < 소리 시작 ≤ 달리기 최고 < 최대 순서, 최소 반경 ≤ 최대 반경, 가장 빠른 걸음 간격 < 박자 끊김 간격, CCTV·잡힘 연출 거리/시간 관계가 맞아야 한다. 어긋나면 Play를 시작하지 않고 로그에 `게임 설정 · 공통 수치(GameRulesComponent): <이유>`를 남긴다. `Game/Content/BabyDoll/LevelDesign/Rules.json`은 맵 공통 값의 기본값이다. 횟수는 양의 정수, 나머지는 Inspector에 표시된 범위의 유한한 값이다. `spaceScale1`은 문서 가져오기 기준 기록이며 기존 배치를 실시간으로 확대하지 않는다. 새 키는 키트 프리팹 `BabyDoll Game`에도 들어 있어 시작 세트 인스턴스에서 바꾼 값이 오버라이드로 저장된다.

### Player Start 걷기 모드

`BabyDoll Game` 없이 `Player Start`만 있는 맵도 에디터 Play에서 걸어 다닐 수 있다. 아트팀 라이팅 맵을 그대로 확인하는 용도다.

- 켜지는 조건: Play World에 `Player Start`가 있고 `BabyDoll Game`(PrototypeMap), 배치된 Player, 걷기 컨트롤러가 없을 때. `PlayerStartWalk.h`
- 캐릭터: `--third-person`과 같은 3인칭 캐릭터(`ThirdPerson/ThirdPersonCharacter.h`, 기본 캐릭터는 뼈대·애니메이션이 있는 곰 인형 `Characters/Doll/Doll.gltf`)와 그 카메라를 Play 중에만 만들고 Stop하면 사라진다. Player Start의 `visualAsset` 모델을 쓴다(Kit/Player Start 기본값은 Doll). A_Doll_Idle/A_Doll_Walk/A_Doll_Run 클립이 있으면 걷기 애니메이션을 재생하고, 클립이 없는 정적 모델은 포즈 없이 그대로 움직인다. 조명·안개·하늘은 추가하거나 바꾸지 않는다.
- 조작(3인칭 게임과 동일): `Walk Play` 창 이미지를 클릭해 마우스 잡기 → WASD 걷기 / Shift 달리기 / 마우스 시점 / Esc 마우스 놓기 / R 시작 위치로.
- 충돌: 맵의 엔진 `BoxColliderComponent`가 하나라도 있으면 박스만 쓴다(박스마다 회전 포함 삼각형 12개, 윗면이 바닥이고 옆면이 벽). `NoCollision`/`Trigger`/Overlap 프리셋은 무시한다. 박스가 하나도 없으면 맵 메시 삼각형을 그대로 쓴다(Player Start만 놓은 아트 맵). `Walk Play` 창에 어느 쪽인지 표시된다.
- 시작 위치: Player Start 아래 가장 높은 바닥(30cm 이하로 묻혀 있으면 그 위)으로 내려놓는다. 아래에 바닥이 없으면 위쪽의 가장 가까운 바닥을 쓴다.
- 검사: `--walk-mode-test`는 `RenderMap.json`을 읽기만 해서 `Intermediate/WalkMode/Maps/RenderMap_WalkTest.json` 복사본으로 (1) 공중 Player Start + 박스 두 개: Doll 착지·벽·W 이동·조명 불변, (2) Player Start만: 메시 바닥 착지를 확인하고 원본 불변을 검사한다.

### 아트 교체

벽/가구/배경의 배치 루트와 `PrototypePlacementComponent`, `designID`는 유지하고 **`Art (replaceable)` 자식**의 Mesh/Material을 교체한다. 메시 위치·회전·크기는 자식 Transform에서 맞춘다. 바닥의 실제 보행 높이와 사물 충돌은 루트 데이터로 유지된다. 새 배경은 이 루트 아래 일반 시각용 자식으로 추가할 수 있다. 유리·발전기·패널·벨트/경고등·군중·잘린 머리도 같은 방식으로 교체한다.

대안으로 배치의 `visualAsset`에 프로젝트 상대 모델/프리팹 경로를 지정하고 `visualTransform`을 맞춘다. 이 슬롯을 사용하면 Play 조립에서 임시 자식 복사를 건너뛴다. 게임 캐릭터는 기존 공용 캐릭터 설정과 애니메이션 바인딩을 재사용한다. 배경 메시를 붙였다고 게임 충돌이 자동으로 변경되지는 않으므로 실제 아트에 맞춰 halfExtents/문 개구부도 검토한다.

### 기준·임시 결정

- 원본은 2D cm 좌표다. 1층 엔진 좌표는 현재 `(1.35*(sourceX-1450), 높이, 1.35*(750-sourceY))`, B1F는 `(sourceX+200, 높이, -650-sourceY)`다. B1F 상부 -640 / 하부 -1280, 최종 창고 -1800은 3D 연결을 위한 편집 가능한 프로토타입 높이다.
- 문 개구부를 원본 치수로 유지하고 크리처 내비게이션 반지름을 28cm로 조정했다. 최종 아트의 폭이 확정되면 이 값과 통과 판정을 함께 재검토한다. 낮은 캐비닛은 크리처 통과를 막는다.
- 플레이어 충돌 반지름은 원본의 좁은 가구 사이에서 접선에 걸리지 않도록 28cm다. `playerRadius`, `investigate1`(160), `investigate2`(320)를 Rules에서 조절한다. 조사 속도에 구형 600cm/s가 섞이지 않도록 층별로 적용한다. 지하 크리처 순찰은 원본 `patrol_hall`의 6개 노드를 `patrol2` 배치로 가져왔다.
- 실제 입력 검사에서 세면대·패널과 겹치던 남자화장실/진열대 창고 통로 끝점, 벽 뒤에 있던 배선 패널 상호작용점, 상자 계단 뒤에 있던 벨트 상행 탑승점을 보정했다. 루트 가구와 벽의 원본 위치는 유지하며, `entryPoint`/`exitPoint`를 편집하면 된다.
- 1층 유리 세 영역은 원본의 세 위치와 크기를 기준으로 삼고, 현재 공간 보정 비율을 함께 적용했다. 어느 것을 처음 밟아도 공통 TRG01_08 돌파가 한 번만 발동하고, 이후에는 해당 위치의 강제 소음을 낸다. 바닥에 교체 가능한 임시 유리 조각을 배치했다. B1F 유리 5개는 기존 소리 동작을 재사용한다.
- 1층 첫 튜토리얼 테이블과 진열장 한 개는 원본 배치에서 진입·출구와 전시실 통로가 겹쳐 이동이 끊기는 문제를 보정했다. 크기를 유지하고 가독성 보정 전 기준점은 (-315,45,500), (200,90,330)이며 현재 맵은 X/Z에 1.35를 곱한 위치다. 양쪽 튜토리얼 테이블은 왼쪽 진입·오른쪽 탈출만 허용한다. 은신 가능한 테이블은 모두 하부가 빈 그레이박스로 표시하고 막힌 진열대와 구분한다. 기획에서 Transform과 entryPoint/exitPoint를 재조정할 수 있다.
- 직원실 병아리는 사용 후 소모되는 30초 프로토타입 값이다(기획서에서 지속 시간/횟수 미정). 배치의 mechanismSeconds로 조절한다. 안쪽 손잡이, 방 밖에서 닫기, 몬스터의 실제 입장과 문 앞 이동, 1초 간격 10회 두드리기를 확인한다. 감금을 출구의 별도 잠금 조건으로 추가하지는 않았다.
- 1층 캐비닛은 서서 지나갈 수 없고 상호작용 후 전용 기어가기 동작으로 통과한다. 시작 포토존의 열린 커튼은 문서대로 걸어서 통과한다.
- radioApproachSpeed는 등장 컷의 이동 속도다. 3초 엘리베이터 컷 뒤 8초 이동 컷을 재생한다. 실제 충돌 경로의 이동이 더 걸리면 라디오 공격 상태에 들어갈 때까지 카메라와 입력 잠금을 유지해 발견 트리거를 놓치는 우회를 방지한다. 0~7초 HUD를 숨기고, 7초부터 표시해 9초에 조작을 시작한다.
- 라디오 잡음 → 안내방송 반복 → 파괴 시 정지를 위치 기반 음원으로 연결했다. `Audio/Prototype/RadioStatic.wav`는 고정 시드로 만든 잡음, `RadioAnnouncement.wav`는 로컬 Microsoft Heami TTS의 임시 한국어 안내방송이다. 최종 아트/음향에서 WAV와 `Config/AudioCues.json`을 교체한다.
- 컷씬은 카메라·자막·게임 상태·임시 메시로 사건을 표현한다. 엘리베이터 이동/머리 절단·솜·군중의 최종 모델·음성·애니메이션은 아트 전달 후 교체할 부분이다.
- UI는 `LevelScenarioUi.cpp`의 임시 ImGui다. 상태/명령 처리와 분리해 향후 엔진 UI로 교체할 수 있다. 한글 사물 이름은 원본 그대로 유지한다. 주요 목표·상호작용·시작 안내·장치 조작법은 한글 이미지 캡션과 벡터 아이콘으로 표시하며, 엔진 폰트 구성을 변경하지 않는다. 지하 장치의 보조 수치/진단 일부는 영어다.

`Tools/BuildLevelScenario.py`는 원본을 처음 가져온 재현용 도구다. **다시 실행하면 Map_Prototype의 생성 배치를 덮어쓴다.** 일반적인 아트/기획 작업에서는 에디터 맵을 편집하고 이 도구를 다시 실행하지 않는다. 원본 사본은 근거 자료로 보존한다.

### 검증

Release x64 빌드 후 저장소 루트에서 실행한다.

```
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-rules-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-edit-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-1f-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-flow-test
Binaries/v143/x64/Release/SeonEngine.exe --babydoll-test
Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-test
```

새 통합 검사는 실제 에디터 Open/Play/Stop, 네이티브 렌더 출력, 등장/라디오까지 AI 경로 이동, 문 분기·두드리기, 파괴·감금·카드·층 이동, 벨트·전원·두 퍼즐·경보·엔딩, 유인 장난감 이동·잡음·일회성 만료, 저장 상태와 LAN 스냅샷 복원을 확인한다. 주요 지점까지의 경로는 실제 바닥/충돌에서 검사하되 문과 이벤트 바리케이드를 연 복사본으로 지형 연결만 확인한다. 진행 검사는 구간별로 플레이어를 배치하고 상호작용을 호출하므로 사람이 처음부터 두 명이서 완주하는 플레이테스트를 대체하지 않는다. 기존 프로토타입 검사는 `Game/Content/BabyDoll/Tests/LegacyPrototype.level.json`의 보존된 원래 맵을 검사한다.

`--level-scenario-1f-test`는 실제 Map_Prototype의 에디터 Play 복사본에서 1층 수장고 → 포토존 → 팸플릿 → 화장실 추격/문 닫기 → 캐비닛 → 왼쪽 테이블 은신/오른쪽 탈출 → 실제 유리 → 바리케이드/지정 테이블 파괴 → 배회 중 통과 → 고객/직원 휴게실 → 안쪽 손잡이/카드 → 판매점 병아리 → 직원실 배치/바깥 대기 → 크리처 입장/문 닫기 → 일회용 카드/계단 → B1F까지 44개 명령 단계를 진행한다. 순간이동, 아이템/플래그 지급, 무적, 충돌 해제를 사용하지 않는다. 문서의 대체 화장실 포효 분기와 양쪽 감금의 실제 10회 두드리기는 구간 통합 검사에서 확인한다.

`--level-scenario-flow-test`는 같은 1층 경로에 지하 엔딩까지 최대 125단계의 연속 입력을 추가한다. 1층 감금에 소비한 병아리를 지하로 들고 가지 않고, 지하에 배치된 별도 인형을 획득해 유인한다. 일반 발 입력/T는 `Simulate`, 지도 닫기/셔터 클릭은 실제 UI intent, 발전기 마우스는 cursor 입력을 사용한다. 첫 병아리 유인으로 이미 창고 안에 들어온 경우에는 보안 지도 상태에 맞춰 추가 유인을 건너뛰고 셔터를 닫는다. 정답·게이지·진행 상태를 직접 고치지 않는다. 문은 실제 선택/상호작용으로 연다. 경로 계산에서만 열 수 있는 문을 통과 대상으로 고려한다.

이 검사는 OS 키 전달, 에디터 창 포커스와 ImGui의 실제 클릭을 검증하지 않는다. 해당 부분은 에디터 UI를 직접 조작하는 플레이테스트로 확인해야 한다. 이번 세션에서는 컴퓨터 제어 도구가 `CreateProcessWithLogonW failed: 1920`으로 시작되지 않아 직접 UI 플레이 완료로 간주하지 않는다. 이번 변경의 로그는 `Intermediate/LV01DocumentBuild.log`, `LV01DocumentIntegration.log`, `LV01DocumentFlow.log`(1층), `LV01DocumentFullFlow.log`(지하 포함)에 기록한다. 로그 경로는 모두 저장소의 `Intermediate` 아래다.

`--level-scenario-edit-test`는 Play 전 원본 편집 World를 직접 렌더해 `Intermediate/LevelScenario_EditGraybox.rgba`에 저장하고, Play에서 편집용 조명이 꺼지는지와 Stop 후 원래 조명이 유지되는지를 확인한다. 통합 검사는 저장된 시작 위치에서 실제 키 매핑(S/마침표)과 게임 이동·충돌 판정을 거쳐 열린 커튼으로 나가는 항목도 포함한다.

LAN 검사는 별도 프로세스 두 개로 다음을 실행한다. 종료 시 호스트 `final state acknowledged`, 양쪽 `desync=no`, `hashChecks>0`을 확인한다. 호스트 정상 종료 직후 참가자의 `partner disconnected`는 종료 순서상 발생할 수 있다.

```
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-net-test --net-host --net-autotest=12
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-net-test --net-join=127.0.0.1 --net-autotest=12
```

엔진·에디터·렌더러와 프로젝트 파일은 변경하지 않는다. 신규 헤더는 기존 Game cpp에서 포함하며 맵 데이터와 게임 컴포넌트 등록 경로를 그대로 사용한다.

### 1층 가독성·성능 보정

- 방의 연결, 문/트리거 대응, 필수 게임 순서를 유지하면서 1층 건축/진입 영역의 XZ를 1.35배로 넓혔다. 가구와 플레이어 크기는 유지해 밀도를 줄였다. 원본 `.levelmap` 사본은 수정하지 않는다.
- 문은 문틀/손잡이/표지판이 있고 실제로 회전해 열린다. 열린 분홍 커튼, 노란 캐비닛, 밑이 빈 은신 테이블, 선반/진열대, 카드/병아리/라디오를 다른 형태로 구분한다. 방별 바닥색과 벽 띠장을 적용했다. 천장은 Play에서만 원래 크기로 표시해 편집 창의 위쪽 시야를 유지한다.
- 긴 상태 텍스트를 목표 카드, 방향 핀, 벽·개구부가 보이는 작은 지도, 양발 키 표시, 소지품 아이콘, 선택 윤곽선과 T 안내로 바꿨다. `Presentation/HudLabels.png`와 `Tools/ApplyLevelPresentation.py`의 캡션 목록을 수정하면 된다. UI는 계속 Game 소유 ImGui다.
- 최종 아트는 배치 루트의 `visualAsset` 또는 `Art readable blockout (replaceable)` 자식 메시를 교체한다. 문틀·표지판은 별도 배치여서 문짝과 함께 움직이지 않는다. 충돌/상호작용 데이터는 계속 루트에서 편집한다.
- `ApplyLevelPresentation.py`는 최초 레이아웃에 한 번 적용하는 도구다. 설치 표식이 있는 맵을 반복 확대하지 않는다. `BuildLevelScenario.py`의 재현 가져오기에서도 호출한다. 일반 아트/기획 작업 중에는 가져오기 도구를 재실행하지 않는다. `spaceScale1`은 가져오기 보정/검증 경로의 기준값이며 실행 중 맵을 자동 확대하는 옵션이 아니다.
- `Rules.json`의 `interactionFacingAngle`으로 정면 상호작용 허용 범위를 조절한다. 맵 밝기는 맵에 배치한 조명(`Map ambient lighting` 등)이 그대로 정한다. `BabyDoll Game` 프리팹과 GameRules는 조명을 만들거나 바꾸지 않는다.
- 게임 길찾기는 최대 8개 지형 격자와 격자별 최대 64개 경로를 보관한다. 벽·바닥·치수 변경은 격자 키를 바꾸고, 문 개폐/가구 파괴는 동적 경로를 갱신한다. 모서리의 원형 충돌 판정을 유지하고 가까운 정적 장애물만 검사한다. 크리처 층의 격자는 로딩 중 준비한다.
- 미사용 층과 편집용 트리거의 메시를 실제 렌더 대상에서 제외한다. 지하 진입 시 1층을 숨기고, 체크포인트 복원 시 원래 메시를 다시 연결한다. 이 처리는 게임 진행/충돌/저장 상태를 바꾸지 않는다.
- `--level-scenario-flow-test`는 실제 HUD도 렌더하며 구간별 CPU 평균/P95/최대 시간을 `PERF`로 출력한다. 기존/개선 로그는 `Intermediate/ReadabilityBaseline.log`, `ReadabilityFlow.log`다. 측정값은 GPU 프레임 시간이 아닌 게임 CPU 구간 비용이다.
- `--level-scenario-review`는 네이티브 Play 월드에서 커튼/화장실/은신 테이블/직원실을 렌더해 `Intermediate/Readable_0~3.rgba`를 저장한다. 이 장면 캡처에는 ImGui 오버레이가 포함되지 않는다. OS 키/마우스 직접 조작은 제어 도구의 1920 오류 때문에 별도 확인이 필요하다.

### 처음 플레이하는 사람을 위한 임시 ImGui 안내

- 에디터에서 Map_Prototype을 Play하면 처음에는 한글 플레이 안내가 나온다. 혼자(S/D, 오른쪽 클릭) / 한 키보드 협동(S/마침표, T)을 선택하고, 조작 설명 아래의 **준비됐어요 · 플레이 시작**을 누른다. 이동은 바라보는 방향으로 두 발을 번갈아 누르는 기존 규칙이다. 시작 연출 9초와 연출 중 조작 제한을 명시한다.
- 발 그림과 키가 반복 점등하는 입력 예시를 보여준다. **키 입력 연습 펼치기**에서 실제 키로 교대 입력을 연습할 수 있다. 연습은 선택 사항이며 캐릭터/게임 시간/진행 상태를 바꾸지 않는다. 같은 발 연속 입력에는 교정 안내를 표시한다.
- Esc로 안내/일시정지 화면에 돌아온다. 현재 목표, 조작법, 모드 선택과 계속 플레이를 한곳에서 제공한다. 개발 도구는 별도 버튼 뒤로 옮겼다. LAN 로비와 호스트/참가자의 기존 일시정지 권한은 유지한다.
- H로 자세한 단계별 힌트를 켜거나 끈다. 목표 핀/거리/미니맵은 유지한다. 진행도는 챕터별 6개 주요 달성 항목을 표시하며, 목표가 바뀌면 짧게 알린다. 금색 핀은 직선 방향 표시이며 벽을 뚫고 따라가는 경로가 아님을 설명한다.
- 은신 중 버튼 유지/해제, 캐비닛 안 교대 입력, 연출 대기, 벨트 자동 이동, 비틀거림과 추격을 각각 안내한다. 20초 이상 제자리면 조작/목표 확인 도움말을 표시한다. 통로의 다음 발은 실제 통로 컴포넌트 상태를 사용한다. 카드로 열 수 있는 문을 단순히 잠겼다고 안내하지 않는다.
- 지하 목표를 상/하부 위치, 소지품, 전원/마스터 카드/감금/발전기/벨트 상태에 맞춰 선택한다. 팸플릿 닫기, 셔터 지도, 발전기의 공 추적/타이밍 입력, 배선 색 선택과 탈출 완료 화면에는 한글 안내와 큰 클릭 영역을 제공한다. 장치를 사용할 때 게임이 계속 진행된다는 점도 표시한다.
- 문구 수정: `Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.json`을 편집한 뒤 Pillow가 있는 Python으로 `Game/Source/BabyDoll/Tools/BuildPlayGuide.py`를 실행한다. `PlayGuide.png`와 `PlayGuideLabels.h`를 함께 생성한다. **맵 가져오기/배치/트리거는 수정하지 않는다.** 생성 헤더의 번호를 직접 수정하지 않는다. UI 텍스처는 세션 종료 시 해제한다.
- 검증: `--level-scenario-guide-test`는 네이티브 Play 복사본에서 입력 연습, H 전환, 재개 시 입력 버퍼 초기화, 지하 목표 분기, 실제 ImGui 한글 텍스처/위젯 생성과 그리기 전후 결정적 상태 보존을 검사한다. `Intermediate/PlayGuideUiTest.log`, `PlayGuideBuild.log`, `PlayGuideFlow.log`, `PlayGuideIntegration.log`에 결과를 기록한다. `Tools/RenderPlayGuideCapture.py`는 검사에서 추출한 **실제 ImGui 정점/텍스처/클립 데이터**를 CPU로 그려 `Intermediate/PlayGuideMenu.png`, `PlayGuideHud.png`로 배치를 확인한다. 이 이미지는 GPU 전체 화면 스크린샷이나 수동 포커스/클릭 검증을 대체하지 않는다.

### 지하 1층 플레이 개선

- 문서의 상부 복도 → 화물 승강기 확인 → 하행 벨트 → 인형 창고/제어실 → 전원실 → 보안실 카드 → 유인/방화셔터 감금 → 발전기 → 배선/역행 벨트 → 승강기 → 조명 3회 엔딩 순서를 안내한다. 제어실 최초 방문과 보안 패널 학습과 제어실 방화셔터 닫기도 목표에 포함한다.
- 방별 바닥색, 투시 가능한 창틀, 손잡이 달린 일반 문과 별도 방화셔터, 낮은 통로 입구, 발전기/연결 소켓/카드 받침대/경보탑을 구분한다. 지하 포획 거리는 60cm 몸체 폭에 맞춰 `Rules.json`의 `catchDistance2`(70cm)로 분리했다. 1층은 기존 판정을 유지한다. 라디오는 배치의 `mechanismSeconds`를 30초로 조정해 이동/패널 조작 여유를 준다. 기존 벨트 입구를 막던 벽은 충돌 없는 개구부로 고치고, 벨트 양끝은 평평하게 연결했다. 원본 문서 사본은 유지한다.
- ImGui에 지하 상태 체크리스트, 상부/하부 지도, 셔터 상태와 감금 가능 표시, 배터리/타이밍 게이지, 배선 색상과 실수 횟수, 벨트 경보 5단계를 표시한다. 장치 창을 연 동안에도 게임은 진행된다.
- 지하 아트는 `Presentation/B1`의 교체 가능한 메시와 배치 자식으로 구성한다. 충돌/트리거/상호작용 범위는 루트 필드에서 수정한다. `ApplyBasementPresentation.py --refresh-details`는 도구가 소유하는 지하 아트와 앵커를 다시 생성하므로 수동 아트 편집 후 무심코 실행하지 않는다. 전체 가져오기 대신 에디터 배치와 `visualAsset` 교체를 사용한다.
- 시나리오 상호작용은 플레이어와의 수평 거리 및 카메라 방향의 기본 좌우 45도 범위로 선택한다. `Rules.json`의 `interactionFacingAngle`로 각도를 조절한다. 프롬프트와 실제 사용은 같은 선택 결과를 사용하며 벽과 다른 층은 차단한다. 좁은 통로 진입은 충돌 검사를 거친 짧은 정렬만 허용한다.
- 게임 실행은 현재 모니터를 채우는 테두리 없는 전체화면으로 시작한다. F11로 전환하며 `--windowed`로 창 모드 실행이 가능하다. `--editor`로 열면 창 모드로 시작한다. Play 화면은 기본적으로 창을 채우고, Esc 안내의 Editor view로 편집 화면을 다시 볼 수 있다. 종료 시 원래 창 스타일/위치를 복원한다. 이 처리는 모두 Game 코드가 담당한다.
- 추가 검증: `--babydoll-window-test`는 실제 창의 모니터 크기/스타일과 복원을, `--level-scenario-b1-review`는 지하 주요 7개 장면을 확인한다. `--level-scenario-guide-test`는 보안 지도/발전기/배선의 실제 ImGui 데이터와 Play 화면 크기 전환도 검사한다.

이번 지하 개선 검증 로그는 `Intermediate/B1ReadabilityFlow.log`(115개 정상 입력 단계, 엔딩 23), `B1ReadabilityUiTest.log`, `B1Integration.log`, `B1ReadabilityRules.log`, `B1Legacy.log`, `B1Edit.log`, `B1FullscreenTest.log`, `B1ReadabilityReview.log`다. LAN은 `B1NetHost.log`/`B1NetGuest.log`에서 1,441틱·203회 해시 비교 불일치 없음과 최종 상태 수신 확인을 검증했다. 새 중간 출력 폴더 `Intermediate/B1FinalCleanBuild/`로 전체 Release 빌드해 컴포넌트 변경 전 증분 산출물을 제외했다. 화면 캡처와 자동 입력 검증이며 OS 키보드/마우스의 직접 손조작은 별도 확인 대상이다.

1층 캐비닛 역방향 탈출 보정: 도착점이 낮은 통로 볼륨에 걸려 서지 못하면 실제 플레이어 반지름 안에서 바깥쪽으로 짧게 기어 나온다. 이동 전 구간의 낮은 자세 충돌과 도착점의 서기 충돌을 모두 검사한다. 여·남 화장실 연결 캐비닛은 세면대와 겹치지 않도록 이동 앵커의 로컬 Z를 -20cm로 보정했다. 배치 루트와 원본 문서는 유지한다. `--level-scenario-rules-test`의 역방향/벽 차단 재현 검사와 `--level-scenario-test`의 1층 4개 통로 양방향·다중 접근 위치 검사가 재발을 확인한다. 이번 로그는 `Intermediate/CabinetFix*.log`다.

### 지하 1층 넓히기·조명·유인물 놓기

- 좁은 통로는 기어서만 지나간다. 통로 충돌의 `passHeight`가 90cm라 선 플레이어(120cm)는 막히고 기는 자세(75cm)만 통과한다. 1층 `L1:tnnifsh3oe1tb`만 예외로 140cm다. 기는 동안 카메라는 플레이어 뒤 240cm, 위 130cm에서 플레이어를 따라가므로 통로 벽에 가려지지 않는다(`TraversalComponent`의 `passageCameraDistance`/`passageCameraHeight`).
- 라디오·인형 같은 유인물은 들고 있을 때 사용하면 바라보는 방향 60/45/30cm 앞 바닥에 놓인다. 바닥 높이 차이가 40cm 안이고 비어 있고 벽에 막히지 않은 첫 자리를 쓴다. 바닥을 내려다볼 필요는 없다. 지정 받침대(인형 창고 미끼 등)는 표시 위치를 정면으로 볼 때만 선택된다.
- `--spread-b1`은 지하 하층(y -1500~-900, x < 2500)을 한 번 넓힌다. 벨트 축(x ≤ -700)은 그대로 두고 x는 1.5배, z < 100은 1.4배로 늘린다. 벽·바닥·문·방 영역·통로 같은 상자형은 양 끝을 옮겨 크기를 늘리고, 나머지는 중심만 옮긴다. 늘린 홀 위에 충돌 없는 천장판 `B1 홀 천장`과 `Kit/Lamp` 조명 10개(`B1 조명 (넓힌 방)`)를 둔다. 조명이 이미 있으면 다시 실행되지 않는다. `--resave-map`은 맵을 읽어 같은 형식으로 다시 저장만 한다.
- B1 순찰 경로 `b1.patrol`의 6개 지점은 넓힌 홀 좌표로 하나씩 옮겼다(경로 루트는 원점).
- 스티치가 닫히는 셔터·문에 몇 cm 파고들면 이동이 모두 거부돼 그 자리에 굳던 문제를 고쳤다. 경로 탐색은 얇은 폭으로 가장 가까운 빈 노드를 찾아 빠져나오고(`LayerNavigation.h`), 이동은 그 노드로 한 번 옮겨 선다(`AgentMovement.cpp`). 닫힌 셔터 너머처럼 갈 수 없는 소리·순찰 목적지는 2초 뒤 도착한 것으로 보고 듣기/다음 순찰 지점으로 넘어간다(`StitchBrainComponent.cpp`). 이전에는 보안 교육에서 제어실 셔터를 내리면 스티치가 그 앞에 끝까지 서 있었다.
- 그래서 `--level-scenario-flow-test`는 B1 홀을 건너기 전에 스티치의 순찰 위치를 기다린다(`monsterAway`, `patrolAhead` 단계).
- 화면 확인용: `--play-map-test --view-at=x,y,z,yaw;...`(전원 켠 상태는 `--view-power` 추가)가 지점마다 `Intermediate/PlayMapView_<n>.rgba`(1280×720)를 남긴다.

### 지하 출구와 다음 행동 안내

- 진열대 창고 북쪽 출입구를 가리던 메인홀 은신 책상을 옆으로 옮겼다. 은신 기능과 사용 횟수는 유지한다. 창고의 망가진 진열대와 지도판은 벽 쪽으로 돌려 이동선이 눈에 보이게 했다. 방, 문, 트리거와 필수 퍼즐 순서는 유지한다.
- 지하 HUD는 큰 **현재 목표**와 **다음 행동/이동할 방**을 분리한다. 긴 설명 때문에 제목까지 작아지지 않도록 제목과 본문의 폭을 별도로 사용한다. H는 상세 설명을 표시한다. 중복 상태 체크리스트는 기본 이동 화면에서 걷어냈다.
- 미니맵의 청록 경로와 가까운 바닥의 청록 점은 실제 충돌 기반 길찾기를 사용한다. 닫힌 문은 통과하지 않으며, 통로 앞에서는 상호작용으로 넘어가도록 다음 방 이름을 안내한다. 경로는 짧게 캐시하고 문 상태 변경 때 갱신한다. 이 안내는 이동/아이템/퀘스트 상태를 바꾸지 않는다.
- 현재 사용할 장치는 금색, 선택 사항/준비되지 않은 장치는 차분한 색으로 구분한다. 사용할 수 없는 발전기·벨트 제어판·승강기는 필요한 준비를 설명한다. 문에는 대상 방과 열기/닫기를 함께 표시한다. 선택 우선순위만 소폭 조정하며 선택 사항 상호작용을 없애지 않는다.
- 보안 패널은 현재 단계에서 필요한 **제어실 방화셔터 내리기** 또는 **인형창고 방화셔터 내리기**를 이름 있는 버튼으로 제공한다. 창고 버튼은 크리처가 실제 안에 있을 때 나타난다. 나머지 지도 원 조작도 유지한다. 버튼은 기존 셔터 intent를 사용한다.
- 유인 도구를 놓을 위치는 `doll.bait` 배치로 분리했다. 탈출 통로에서 떨어진 창고 안쪽을 가리킨다. 테스트도 같은 배치를 읽는다. 아트/기획에서 루트 위치를 수정할 수 있다.
- 경보는 문서의 강제 소음으로 유인 소리보다 우선한다. 장치 창을 닫아도 경보의 실제 발생 장치를 유지한다. 방화셔터의 `triggerTarget`에는 소속 방의 designID를 저장해, 경보 반응 중 관계없는 옆 방 셔터가 크리처 이동을 붙잡지 않게 한다.
- 이번 검증 로그는 `Intermediate/B1Usability*.log`다. 출구 직선 여유 공간, 일반 교대 입력의 출구 왕복, 닫힌 문 차단, 기존 은신 기능과 장치별 준비 안내를 검사한다. 연속 진행 검사는 제어실↔진열대 창고↔동력제어실 및 인형창고의 명시적 통로 사용을 포함해 최대 125단계다. `B1GuideNextAction.png`/`B1GuideSecurityReady.png`는 실제 ImGui draw data의 배치 미리보기이며, `B1Readable_6.png`는 열린 창고 출입구의 네이티브 장면 캡처다.


### Map_Prototype 트리거 편집

- `enter` 영역은 Play에서 엔진 `BoxColliderComponent`의 `BindBeginOverlap`/`BindEndOverlap`으로 감지한다. 저장된 월드 Transform과 halfExtents로 실행용 센서를 만들고 플레이어 기준 위치에 반크기 0.05cm의 검지 박스를 따라 붙여, 기존 위치 기준 범위를 유지한다. 엔진 물리 스텝의 겹침 상태를 다음 시나리오 틱에서 문서 순서로 소비하며 조건/대상 스크립트/1회·반복 실행과 컷신·탑승 중 보류는 기존 경로를 사용한다. `start`/`signal`/문서 닫기 같은 이벤트형은 기존 이벤트 경로를 유지한다. 센서는 Play 전용이며 F7 편집·저장 데이터와 체크포인트 형식은 바꾸지 않는다.
- 편집 화면의 **BabyDoll 트리거 표시 (F7)** 창에서 프레임 표시와 전체/1층/지하 필터를 선택한다. 초록 프레임은 실제 진입 영역, 주황은 이벤트 연결 표식, 회색은 비활성 트리거다. 이벤트 표식은 기본적으로 숨기며 **이벤트형도 표시**를 켜서 확인한다. 지하의 이벤트형 트리거를 볼 때 이 옵션을 켠다.
- 프레임을 클릭하거나 Hierarchy에서 `TRG01_`/`TRG02_` 개체를 선택한다. 기존 선택 윤곽선과 F로 초점 맞추기를 그대로 사용한다. Inspector의 `PrototypeTriggerVolumeComponent`를 펼치면 ID, 중심 위치, 전체 크기, 발동 시점/대상/횟수, 활성화, 한 번만 실행 여부를 확인·수정할 수 있다.
- 위치는 기존 Transform 이동 조작 또는 **중심 위치 (로컬 cm)** 로 수정한다. 영역 크기는 **전체 크기**의 X/Y/Z 또는 기존 Transform 배율로 바꾼다. 전체 크기는 반지름이 아닌 각 축의 길이다. 위치와 크기를 바꾸면 프레임과 실제 판정이 함께 바뀐다. 맵의 트리거는 루트 개체다. 부모를 추가할 경우 위치/크기 값은 부모 좌표계 기준이며 부모 배율도 최종 영역에 적용된다.
- 선택한 컴포넌트가 Inspector에 펼쳐져 있으면 F7 창에 조건과 동작의 전체 설명을 줄바꿈해 표시한다. 조건은 모두 충족해야 하는 AND이며 실행 동작은 위에서부터 순서대로다. 알려진 명령과 대상은 한국어로 풀어 쓰고 원문 코드를 함께 보존한다. **조건 코드 편집**과 **실행 코드 편집** 목록에서 한 항목씩 수정하고 Enter로 적용한다. 목록의 추가/삭제 조작도 기존 Inspector를 사용한다. 발동 이벤트 코드와 대상/연결 ID도 수정할 수 있다. 원문 DSL 정의는 `LevelScenarioRuntime.cpp`의 조건/명령 처리와 기존 트리거 항목을 참고한다.
- `enter`는 플레이어의 실제 영역 진입을 검사한다. `start`, `readClose`, `close`, `signal` 등은 지정 이벤트와 대상/신호가 일치할 때 실행된다. **이벤트형 표식의 위치/크기를 바꾸어도 발동 범위가 생기지 않는다.** 프레임/정보 창에서도 이 차이를 표시한다.
- Ctrl+Z/Y, Ctrl+S와 기존 맵 열기/저장, Play 복사를 재사용한다. 프레임과 편집 안내는 Play에서 숨긴다. 표시 필터는 편집 세션용이며 트리거 활성 상태를 바꾸지 않는다. 개별 프레임 표시 설정은 저장된다.
- Game 소유 `PrototypeTriggerVolumeComponent`가 기존 StaticMesh 선택/윤곽선/Inspector 기능을 사용한다. 각 트리거의 기존 halfExtents를 50cm로 정규화하고 동일한 실제 크기를 Transform 배율에 보존했다. 직접 halfExtents를 고치지 말고 전체 크기 또는 Transform 배율을 사용한다. 보조 메시/머티리얼은 `Game/Content/BabyDoll/TriggerAuthoring`의 공용 자산이며 일반 트리거 편집에서 교체하지 않는다. 기존의 선택하기 어려운 4개 선 자식 대신 루트 프레임 하나를 사용한다.
- `Tools/InstallTriggerAuthoring.py`는 현재 맵에 편집 컴포넌트와 공용 자산을 설치하는 멱등 도구다. 원본 문서를 다시 가져오지 않는다. 전체 가져오기 도구도 마지막 단계에서 같은 설치를 적용한다. 일반 기획 작업에서는 설치/가져오기 도구를 반복 실행할 필요가 없다.
- 검증 명령: `Binaries/v143/x64/Release/SeonEngine.exe --trigger-authoring-test`. 실제 Map_Prototype의 임시 사본에서 네이티브 선택/Inspector, 프레임 경계, 크기·위치·조건·동작 수정, 빈 목록 항목 추가, Undo/Redo, 저장/재열기, Play의 실제 판정과 Stop 복원을 확인한다. 원본 맵을 검사 중 덮어쓰지 않는다. `Intermediate/TriggerAuthoringTest.log`, `TriggerAuthoringBuild.log`, `TriggerAuthoringEdit.log`, `TriggerAuthoringFlow.log`에 결과를 기록했다. 연속 진행 검사는 1층부터 지하 엔딩까지 125단계를 통과했다. `TriggerAuthoring_Frame.rgba`는 네이티브 프레임 렌더 출력, `TriggerAuthoring_Info.json`은 임시 편집 데이터로 선택한 정보 창의 실제 ImGui draw data다. 이 검사는 OS 마우스/키보드의 직접 손조작을 대체하지 않는다.


### 범용 은신처 출입 안정화

- 은신 처리는 `HideTableComponent`에서 공통으로 계산한다. 가구 이름/메시/designID로 직원실 책상만 예외 처리하지 않는다. 제작 시 기존 `PrototypePlacementComponent`를 붙이고 Box/Model의 `behavior=Hiding`, `collision=true`와 실제 몸체에 맞는 `halfExtents`/`collisionOffset`을 설정한다. `visualAsset`은 별도로 교체할 수 있다. `hidePoint`, `entryPoint`, `exitPoint`는 오브젝트 로컬 좌표이며 숨는 발 위치를 바닥에 맞춘다.
- 회전·배율이 적용된 충돌 몸체와 실제 플레이어 반지름/서기 높이로 출구를 계산한다. 고정 160cm 보정 한도를 제거했다. 지정 출구가 벽에 걸리면 몸체 밖의 더 가까운 안전한 서기 위치를 검사하고, 출구 축이 0이면 진입 방향/기본 축에서 계산한다. 다른 물체와 바닥, 낮은 자세의 전체 이동 구간을 계속 검사한다.
- 일반 은신처는 지정 네 방향이 모두 막혔을 때 실제 들어온 위치로 돌아가는 경로를 다시 검사한다. `hidingExitMask=15`에서만 이 대안을 사용한다. 방향 제한이 있는 튜토리얼의 왼쪽 진입/오른쪽 탈출은 유지한다. 새 장애물이 생긴 경로로 순간이동하지 않는다.
- 진입 시점에 들어가는 경로와 설 수 있는 출구를 먼저 검사한다. 안전한 출입이 불가능하면 이동 상태와 소지품/사용 횟수를 유지하고 진입을 거절한다. 겹친 가구·벽이나 바닥이 없는 배치를 무시하고 숨기는 방식으로 처리하지 않는다.
- 라디오 공격/문 두드리기도 사용하는 공용 `Smashing` 애니메이션 상태가 다른 은신처의 탈출을 막지 않게 했다. 현재 점유한 파괴 가능한 은신처를 근처의 실제 AI가 공격 중일 때만 기존 파괴 대기 제한을 적용한다. 기본 조작은 계속 상호작용 버튼을 누르는 동안 숨기, 놓으면 탈출이다.
- 검증: `--level-scenario-rules-test`는 큰 몸체, 빈 출구 축, 벽 옆 출구, 대각선 진입 복귀, 방향 제한, 새 장애물과 바닥 부재를 검사한다. `--level-scenario-test`는 실제 Map_Prototype 양 층의 은신 오브젝트 출입 경로, 직원실에서 숨기 입력 해제 후 이동 복귀, 관계없는/실제 파괴 동작의 구분, 실패 시 사용 횟수 보존을 검사한다. 기존 단위·프로토타입 검사와 125단계 엔딩 연속 진행도 통과했다. 로그는 `Intermediate/HidingFix*.log`이며 OS 입력의 수동 플레이 검사를 대체하지 않는다.


### 은신 위치 시각화·편집 (F8)

- Map_Prototype의 양 층 은신처 15개에 Game 소유 편집 컴포넌트와 세 위치 마커를 추가했다. **파란 화살표=진입, 보라 십자=숨는 위치, 문틀=지정 탈출 위치**다. 바닥 십자의 중심이 실제 좌표다. 진입/탈출이 같은 위치여도 위쪽 기호를 좌우로 벌려 각각 선택할 수 있다. 아트 메시나 실제 게임 충돌은 추가하지 않는다.
- 마커를 클릭하거나 Hierarchy의 `은신 진입 위치`, `은신 숨는 위치`, `은신 지정 탈출 위치` 자식을 선택한다. 기존 이동 기즈모, F 초점 맞추기, Inspector의 **위치 (부모 로컬 cm)** 를 사용한다. 부모의 `PrototypeHidingAuthoringComponent`에서도 세 위치를 한곳에서 편집한다. 부모 Transform 위치·회전·배율을 변경하면 마커와 실제 게임의 위치가 함께 바뀐다. 마커의 회전/배율은 기호 모양에만 영향을 주므로 위치 편집에는 이동 조작을 사용한다.
- **F8** 창에서 전체/1층/지하 필터와 마커 표시를 전환한다. 편집 컴포넌트 또는 마커를 선택하고 Inspector를 펼치면 진입·숨기·지정 탈출점의 상태, 실제 안전 출구 수, 방향 제한, 위에서 본 배치와 실제 탈출 좌표를 표시한다. **초록=지정 출구 여유, 주황=지정점은 막혔지만 대체 출구 가능, 빨강=막힘, 회색=비활성**이다. 진입/숨기 공간이 잘못된 경우 해당 마커도 빨강으로 표시한다.
- 판정은 실제 Play와 같은 `ComposeContentGameplaySpace`, `HideTableComponent::CanEnter/AvailableExits`를 사용한다. Rules.json의 playerRadius, 서기 120cm/기어가기 45cm, 실제 바닥·충돌·방향 마스크·진입 복귀 경로를 검사한다. 주변 충돌의 위치·크기·활성 상태나 위치 마커를 바꾸면 결과를 다시 계산한다. 정적 배치 기준 진단이므로 Play 중 문 개폐·파괴·이동 물체는 결과를 바꿀 수 있다. 문서의 단방향 튜토리얼 출구는 제한을 유지한다.
- **진입·탈출 방향 (4방향)**: Hierarchy에서 `은신 진입 위치` 또는 `은신 지정 탈출 위치` 마커를 선택하고 Inspector의 `방향 / 앞·오른쪽·뒤·왼쪽` 체크박스로 켜고 끈다. 앞은 숨는 위치에서 그 마커 쪽이다. 진입 마커는 `hidingEntryMask`, 탈출 마커는 `hidingExitMask`(1/2/4/8)를 바꾼다. 예전 `hidingEntrySideOnly=true`는 "앞만"(1)으로 읽힌다. 숨는 위치 마커에는 방향이 없다.
- 마커에는 켜진 방향마다 화살표가 붙고 체크 즉시 바뀐다. 마커는 숨는 위치 반대쪽을 향하도록 자동으로 돌아간다. 모든 방향을 끄면 회색, 막혔으면 빨강이다. 방향별 "들어갈 수 있음/막힘"은 F8 창에 표시한다. 화살표 메시는 `HidingAuthoring/Directions/{Entry,Exit}_<마스크>.gltf`이다.
- 진입: 플레이어가 서 있는 쪽(숨는 위치 기준 90도 구역)이 켜져 있어야 숨기 상호작용이 뜬다. 탈출: 숨은 채로 이동 키를 누르고 상호작용 버튼을 놓으면 그 방향(카메라 기준)의 출구로, 이동 키가 없으면 카메라가 보는 쪽 출구로 나간다. 켜진 방향 중 막힌 곳은 건너뛴다.

- 새 모델/박스도 `PrototypePlacementComponent.behavior=Hiding`와 충돌/로컬 위치를 설정하고 `PrototypeHidingAuthoringComponent`를 추가한 뒤 **없는 위치 마커 만들기**를 켜면 동일한 편집 도구를 사용한다. 생성은 기존 Inspector 수정 경로를 사용해 Undo/Redo에 참여하며 이미 있는 마커를 중복 생성하지 않는다. 개별 마커의 역할은 고정되어 있으므로 필요한 은신처를 복사할 때 부모 오브젝트 전체를 복사한다.
- 마커 자식의 Transform을 위치의 기준으로 사용하고 기존 entryPoint/hidePoint/exitPoint의 저장 getter와 Play 수집도 같은 값을 읽는다. 기즈모 이동 직후 저장해도 이전 좌표를 저장하지 않는다. 기존 필드로 수정하면 마커를 즉시 갱신한다. Ctrl+Z/Y, Ctrl+S, 맵 재열기를 지원한다. Play에서는 마커를 숨기고 F8 편집 진단 계산도 중단한다. Stop하면 편집 표시로 복귀한다.
- `Tools/InstallHidingAuthoring.py`는 기존 은신 배치·게임 규칙·위치를 바꾸지 않고 편집 마커와 공용 자산만 설치하는 멱등 도구다. 전체 문서 가져오기 마지막 단계에도 연결했다. 평소 아트/기획 작업에서는 다시 가져오지 않고 에디터에서 수정한다.
- 검증: `--hiding-authoring-test`는 실제 맵의 임시 사본으로 선택 강조, 기즈모/Inspector 위치 연결, 부모 회전·배율, 잘못된 값 거절, Undo/Redo, 저장·재열기, 장애물 추가·크기 변경·제거에 따른 주황/빨강/초록 표시, 임의 오브젝트의 마커 생성, Play 실제 좌표와 안전 출구 일치, 실제 숨기·탈출, Stop 복원을 검사한다. Release x64 빌드와 기존 트리거/규칙/통합/편집/프로토타입 검사 및 엔딩까지 125단계 자동 진행을 통과했다. LAN 검사는 요청에 따라 제외했다.
- 로그: `Intermediate/HidingAuthoring*.log`. `HidingAuthoring_Frame.png`는 네이티브 GPU 장면 캡처, `HidingAuthoring_Info.png`/`HidingAuthoring_Blocked.png`는 정상/막힘 상태의 실제 ImGui draw data 배치 미리보기다. 사본에서 바꾼 검사 좌표를 사용하며 수동 OS 마우스/키보드 검증을 대체하지 않는다.


### 지하 감금 경고와 퍼즐 안내

- 발전기 소음 셔터 파괴는 기획(프로토타입) 값인 3.2초로 되돌렸다. `Rules.json.generatorShutterBreakSeconds`와 셔터별 `generatorShutterBreakSeconds`로 계속 조정할 수 있다. 경보가 멈춰도 스티치는 포기(Patrol 복귀)하거나 추격으로 바뀌기 전까지 막힌 셔터를 계속 두드린다(`alarm.pursuit`).
- 문 해제 조건(`unlockCondition`): 조건이 참이 될 때까지 문을 잠그고, 한 번 참이 되면 `unlocked:<id>` 플래그로 영구 해제한다. 발전기는 전력만 필요하고 진행도(`deviceProgress`)는 Esc 후에도 유지된다. 화물 카드 리더는 1초 유지·230cm 이내(`cargoReadSeconds`, `cargoReadRange`).
- 셔터 손상은 기존 저장 단위에 누적한다. 발전기/다른 경보로 전환해도 손상은 보존되며 저장 형식을 바꾸지 않는다. 두드릴 때 매초 실제 셔터 위치에서 소리를 내고, 퍼즐 창에 남은 내구도와 현재 소음에 계속 노출될 때의 버팀 시간을 표시한다. 소음이 멈추면 내구도 %로 표시한다. 셔터가 파괴되거나 직접 열리면 감금 해제를 안내한다. 장치를 닫고 이동할 때도 감금 해제/경보 안내를 표시한다.
- 발전기: 마우스 커서를 파란 공 위에 유지해 추적 게이지와 초록 판정 구간을 넓힌다. 움직이는 흰 선이 초록 구간 안에 오면 혼자는 오른쪽 클릭, 협동은 T를 누른다. 타이밍 성공 5회면 완료된다. 공 추적/타이밍을 ①/②로 구분하고 추적 반응, 판정 가능 상태와 성공 칸을 표시한다.
- 배선: 시작 전에는 답을 숨긴다. 파랑/분홍 키 또는 버튼으로 시작하며 첫 입력은 답으로 소비하지 않는다. 오른쪽 금색 칸부터 선을 왼쪽 끝까지 따라가 색을 입력한다. 파랑은 S, 분홍은 혼자 D/협동 .이다. 10초 안에 5개를 채운다. 마우스 선 강조, B/P 식별, 현재 칸 강조, 제한 시간, 오답/시간 초과·실수 3회 경보 규칙을 표시한다. 정답과 배선 무작위 규칙은 유지한다.
- Game 소유 ImGui/한글 이미지 캡션을 재사용한다. 문구는 `Presentation/PlayGuide.json`, 생성은 `Tools/BuildPlayGuide.py`에서 관리하며 추가 캡션 수에 맞춰 아틀라스 높이를 계산한다. 엔진/에디터/렌더러는 수정하지 않는다.
- 검증 로그는 `Intermediate/B1Puzzle*.log`다. 규칙 검사에서 서로 다른 파괴 속도와 누적 손상/경고 시간 일치를 검사한다. 실제 Map_Prototype 통합 검사에서 발전기 소음 15초의 감금 유지와 장시간 소음에 의한 실제 셔터 파괴를 확인했다. ImGui draw data와 그리기 전후 상태 보존 검사, 125단계 엔딩 연속 진행을 통과했다. `B1GuideGenerator.png`에는 두드리기 경고/내구도/공 추적/타이밍 안내, `B1GuideWiring.png`에는 순서와 입력 안내를 확인했다. 자동 검사이며 수동 OS 조작을 대체하지 않는다. LAN 연결 검사는 제외했다.

### 컴포넌트로 콘텐츠 조립하기

엔진의 기존 Add Component / Inspector / Hierarchy / Undo / 저장 / Play 복사를 사용한다. 게임 기능은 아래 컴포넌트가 같은 기존 콘텐츠 런타임으로 전달한다. 한 오브젝트에는 콘텐츠 기능 컴포넌트를 하나만 붙인다. 메시·머티리얼·조명과 편집 보조 컴포넌트는 함께 사용할 수 있다. 다른 기능을 연결할 때는 자식/별도 오브젝트와 트리거를 사용한다.

| 부착할 컴포넌트 | 편집하는 기능 |
| --- | --- |
| `HidingContentComponent` | 임의 모델의 은신·출입점·충돌·방향 제한. 은신 편집 도구를 자동 부착하며 위치 마커는 Inspector에서 생성한다. |
| `DoorContentComponent`, `ShutterContentComponent` | 개폐·잠금·열쇠·회전·소리, 셔터 소속 방과 일반/발전기 파괴 시간. 시간 0은 맵 공통값을 사용한다. |
| `PickupContentComponent`, `LureContentComponent` | 습득 ID, 유인 지속 시간·소음 범위 등 기존 아이템 동작. |
| `PassageContentComponent`, `ConveyorContentComponent` | 자기 진입/탈출점과 이동 시간. 새 conveyor는 원본 벨트 ID 없이 자기 완료 상태/신호를 사용한다. |
| `GeneratorPuzzleComponent`, `WiringPuzzleComponent` | 장치별 활성 조건, 성공 개수/배선 칸 수 1~16, 실수 한도 1~9, 제한 시간, 추적·판정·공 이동 속도, 경보 시간, 완료 상태와 성공/실패 신호. |
| `TriggerContentComponent`, `SwitchContentComponent` | 영역 진입/이벤트 또는 직접 상호작용으로 조건을 검사하고 지정 단계를 실행한다. 트리거는 영역 편집 도구를 자동 부착한다. |
| `ReadableContentComponent`, `SecurityPanelContentComponent` | 안내 읽기와 같은 층 셔터 지도 제어. |
| `GlassContentComponent`, `BreakableContentComponent`, `NoisePropContentComponent` | 기존 유리·파괴·충돌 소음 소품 동작. |
| `AreaContentComponent`, `GroundContentComponent` | 방 판정 영역, 바닥·경사·높이. |
| `PlayerStartContentComponent`, `EnemyStartContentComponent`, `PatrolContentComponent`, `CheckpointContentComponent`, `SoundEmitterContentComponent` | 시작·순찰·체크포인트·음원. |

아트는 오브젝트 또는 자식의 기존 StaticMesh/Material을 교체한다. **아트 크기로 충돌 맞추기**를 실행하면 메시 정점의 로컬 경계로 충돌 중심/크기를 맞춘다. 편집용 위치 마커는 계산에서 제외한다. 문처럼 실제 통과 공간과 회전축이 중요한 물체는 계산 후 충돌과 진입점을 확인한다. 임의 메시를 붙였다고 바닥이나 안전 출구가 자동 생성되지는 않는다.

명시적인 designID가 없으면 오브젝트에서 안정적인 참조 ID를 만든다. Inspector의 실제 참조 ID로 확인할 수 있다. 복사된 원본 ID도 자동 분리한다. 자기 상태/신호에는 `$self`를 사용한다. 다른 물체를 가리킬 때는 문자열 ID 대신 컴포넌트 참조 선택기를 사용하면 기존 네이티브 계층 복사에서 함께 복사한 대상에 재연결된다. 외부 상태 이름이나 수동 ID 문자열은 의도한 공용 이름인지 직접 확인한다.

#### 컴포넌트별 Inspector 필드 (`ContentFieldViews.h`)

모든 콘텐츠 컴포넌트는 같은 `ContentItem` 데이터를 같은 필드 이름으로 저장한다. 저장 필드는 내부 기반 타입 `ContentPlacementData`에 숨겨져 있다. Inspector에는 컴포넌트마다 자기 기능에 쓰는 필드만 편집용 보기(`…View`, 저장 안 됨)로 나온다. 예를 들어 문에는 퍼즐·은신 필드가 보이지 않는다.

- 예전 맵의 `PrototypePlacementComponent`는 `LegacyPlacementComponent`로 열리며 모든 필드를 보여 준다. 파일 형식과 기존 맵·프리팹·오버라이드는 바뀌지 않는다.
- 컴포넌트에 필드를 보이게 하려면 `ContentFieldViews::Profile`의 해당 타입 목록에 필드 이름을 추가한다.
- 새 저장 필드는 `PrototypeMapComponent.cpp`에서 `ContentFieldViews::Expose`로 등록한다.
- 새 저장 필드를 추가한 뒤에는 `--export-content-prefabs`로 키트 프리팹을 다시 내보낸다. 엔진은 원본 프리팹에 이미 있는 필드의 변경만 오버라이드로 기록하므로, 다시 내보내지 않으면 세트 프리팹에서 그 필드 값이 사라진다.

**문·열쇠 연결.** 문의 **여는 열쇠 오브젝트**(`requiredKeyObject`)에 같은 맵의 Pickup을 지정하면, Play가 그 쌍에 다른 문·열쇠와 겹치지 않는 키 번호(1000부터)를 자동으로 준다. 같은 세트 프리팹을 여러 번 놓아도 각 문은 자기 세트의 열쇠로만 열린다. 지정하지 않은 문은 기존 `requiredKeyID` 번호를 그대로 쓴다.

#### 1층(Map_Prototype) 상호작용 오브젝트는 프리팹 인스턴스

`--prefabize-1f`가 Map_Prototype 1층의 상호작용 오브젝트를 맵에 박힌 사본에서 프리팹 인스턴스로 한 번 바꿨다. 바꾸기 전과 위치·값·아트가 같은지 검사한 뒤에만 맵을 쓴다. 이미 바뀐 맵에는 다시 실행되지 않는다. `--prefabize-b1f`는 지하 1층(y < -500)에서 아직 인스턴스가 아닌 루트 오브젝트를 모두 바꾼다. 키트에 있는 종류는 키트 인스턴스가 되고(바닥·마커·트리거는 루트가 기능을 가진 한 층짜리 키트), 나머지는 종류마다 첫 오브젝트로 `Game/Content/Prefabs/Level_B1F/` 프리팹을 만든 뒤 인스턴스로 바꾼다. 규칙이 없는 B1 오브젝트가 하나라도 있으면 맵을 쓰지 않고 멈춘다. `--prefabize-rest`는 두 층에 남은 루트(1층 벽·가구·바닥·방·트리거·마커·조명·표지, 시작 위치, 순찰 경로, 플레이어, 스티치)를 모두 인스턴스로 바꾸고 맵 전체 설정 10개만 남긴다. 이미 있는 프리팹은 다시 쓰지 않고, 모든 메시·조명·카메라·리그가 같은 자리에 있는지도 확인한다. 프리팹 폴더 안내는 `Game/Content/Prefabs/README.md`에 있다.

- 여러 개인 것은 키트 프리팹 하나의 인스턴스다: 문 8개는 `Door`, 은신 테이블 7개는 `Hiding Spot`, 통로는 `Crawl Passage`, 태엽 병아리는 `Lure`. 문마다 다른 잠금·열쇠·디자인 ID·크기·아트는 인스턴스 오버라이드로 남는다. 키트 프리팹의 기능을 고치면 모든 인스턴스에 반영된다.
- 하나뿐인 소품은 자기 프리팹을 받았다: `Items/Staff Card`, `Items/Pamphlet`, `Triggers/Inner Door Lever`, `Sounds/Radio`, `Passages/Curtain`, `Passages/One-way Partition`.
- 겉모습 교체: 인스턴스의 `Art … (replaceable)` 자식 메쉬를 바꾸거나, 기능 컴포넌트의 **아트 교체** 필드에 glTF/프리팹 경로를 넣는다. 기능은 그대로다.
- 은신 테이블은 자식 `은신 진입 위치`, `은신 숨는 위치`, `은신 지정 탈출 위치`를 뷰포트에서 끌어 위치를 정한다.
- Play에서 표시 이름은 인스턴스 루트 이름(예: `여자화장실 문`)이다. 안쪽 기능 조각 이름(`Door · 기능`)은 프리팹 것이다.
- 맵이 인스턴스로 쓰는 키트 프리팹은 `--export-content-prefabs`가 다시 내보내지 않는다(`[KEEP]`). 다시 내보내면 프리팹 안 ID가 새로 뽑혀 맵의 오버라이드가 모두 떨어진다.

#### 순찰 지점 표시

순찰 경로(`PatrolRouteComponent`)의 자식 지점마다 에디터 전용 핀(`PatrolPointMarkerComponent`, `Game/Content/BabyDoll/PatrolAuthoring/Point.gltf`)이 붙는다. 첫 지점은 빨강, 나머지는 주황이다. 뷰포트에서 핀을 눌러 지점을 고르고 옮길 수 있다. 레벨 에디터가 핀이 없는 지점(새로 추가하거나 복제한 지점)에 자동으로 붙이고, Play에서는 숨긴다.

#### 변형·세트 프리팹 (`Game/Content/Prefabs`)

에디터 Content Browser의 `Prefabs/Common` 폴더에 있다. 각 변형은 키트 프리팹(`Game/Content/Prefabs/Kit`)을 중첩하고 값만 바꾼다. 그래서 키트 프리팹을 고치면 모든 변형에 반영된다. 변형을 다시 만들려면 `--export-kit-variants`를 실행한다. 키트를 내보내는 `--export-content-prefabs`는 변형을 덮어쓰지 않는다.

| 파일 | 내용 |
| --- | --- |
| `Doors/Door` | 모든 문에 쓰는 문 하나. 처음에는 열려 있다. 잠금(`initiallyLocked`), 열쇠 번호, 해제 조건, 여는 열쇠 오브젝트는 놓은 문마다 Inspector에서 정한다. |
| `Doors/Door and Key` | 문과 열쇠 한 쌍. 여러 번 놓아도 각 문은 자기 세트의 열쇠로만 열린다. |
| `Hiding/Table Hiding Spot` | 테이블. 네 방향 모두로 들어가고 나온다. |
| `Hiding/Cabinet Hiding Spot` | 높은 캐비닛. 앞쪽으로만 들어가고 나오며, 은신 카메라 값이 따로 있다. |
| `Triggers/Door Switch` | 스위치와 문 세트. 스위치를 누르면 같은 세트의 문이 열린다. |
| `Triggers/Subtitle Trigger` | 들어가면 자막을 띄운다. 자막 문구는 실행 단계의 `text`에서 바꾼다. |
| `Triggers/Enemy Call Trigger` | 들어가면 트리거 위치에 강제 소음(반경 1500)을 내서 스티치를 부른다. |
| `Structure/Wall 100`, `Wall 200`, `Wall 400` | 길이만 다른 벽. 높이 320, 두께는 키트 벽과 같다. |
| `Structure/Floor 200`, `Floor 400` | 정사각형 바닥. |
| `Structure/Ramp` | 폭 200, 길이 400의 경사로. +z 방향으로 100만큼 올라간다(`groundRise`). 회전은 무시되므로 방향을 바꿀 수 없다. |
| `Structure/Stairs` | 경사로와 같은 크기의 5단 계단(`order` = 단 수). |
| `Structure/Low Furniture`, `Pillar` | 책상·상자 크기 충돌과 기둥. `Block` 키트의 크기만 바꿨다. |
| `Passages/Crawl Hole in Wall` | 기어가는 통로 양옆에 벽 200을 세웠다. |
| `Passages/Narrow Gap` | 벽 두 개 사이의 폭 100 틈. 플레이어가 지나갈 수 있다. |
| `Items/Small Key` | 작은 열쇠(상호작용 반경 90). |
| `Items/Short Lure`, `Long Lure` | 유인물 5초·반경 1200, 12초·반경 2500. |
| `Props/Breakable Vase`, `Breakable Crate` | 부딪히면 깨지는 꽃병과 상자. 깨지기 전까지 길을 막는다. |
| `Props/Squeaky Board` | 밟으면 소리가 나는 바닥판. |
| `Signs/Warning Sign`, `Direction Sign` | 문구만 다른 표지판. 문구는 **표지판 문구**(`triggerActions`) 필드에서 바꾼다. |
| `Puzzles/Easy Generator` | 3번 성공하면 끝나는 발전기. 실수는 5번까지 허용한다. |
| `Puzzles/Hard Wiring` | 8칸 배선. 실수는 2번까지 허용한다. |
| `Rooms/Room with Shutter and Panel` | 방 영역, 그 방의 셔터, 셔터를 여닫는 보안 제어판 세트. 여러 번 놓아도 각 제어판은 자기 세트의 셔터만 움직인다. |
| `Conveyors/Conveyor 200`, `Conveyor 800` | 길이별 컨베이어. 탑승·하차 위치와 이동 시간(100당 1초)이 길이에 맞춰져 있다. |
| `Sounds/Radio Static Loop` | 게임 사운드 루프의 효과음만 라디오 잡음으로 바꿨다. |
| `Sounds/Loud Breakable` | 깨지는 소리를 반경 2500에서 듣고 스티치가 쫓아오는 깨지는 물건. |
| `Start/New Map Starter Set` | 새 테스트 맵에 필요한 것 한 번에: BabyDoll Game, Player, 바닥 2000, 스티치 시작, 첫 순찰 경로. |

키트에 다음을 추가했다. 모두 루트가 바닥 높이의 점이고, 기능 조각이 그 위에 선다.

- `Switch`: 기둥형 스위치. 자막 단계가 1개 있다.
- `Block`: 가구·기둥용 충돌 상자.
- `Breakable`: 부딪히면 깨진다.
- `Noise Prop`: 부딪힐 때마다 소리를 낸다.
- `Sign`: 읽는 표지판.
- `Room`: 방 영역. 셔터의 소속 방과 `playerInside:`·`monsterInside:` 조건이 이 영역을 가리킨다.
- `Security Panel`: **감시 셔터**에 연결한 셔터를 올리고 내린다. 감시 셔터가 비어 있는 제어판(Map_Prototype의 스토리 제어판)은 예전처럼 스토리 단계를 따른다.
- `Conveyor`: 가까운 끝에서 사용하면 탑승 위치에서 하차 위치까지 태워 주고 **완료 상태**를 켠다.
- `Ambient Sound`: 환경음. WAV 하나를 그 위치에서 반복 재생한다. 스티치는 듣지 않는다.
- `Checkpoint`: 들어가면 저장한다. 다시 시작할 때 루트(바닥) 위치에서 나온다. 상자는 바닥 아래로 20 내려가 있어서, 바닥에 선 플레이어는 항상 상자 안에 있다.

은신 카메라 위치는 은신처의 **은신 카메라** 필드 4개(높이, 바라보는 높이, 거리, 시야각)로 은신처마다 정한다.

`--component-map-test`는 다음을 함께 검사한다.

- 컴포넌트별 Inspector 필드
- 키트 프리팹 전부를 바닥에 놓았을 때 Play에서 바닥 위에 서는지
- 문·열쇠 세트를 두 번 놓았을 때 각 세트의 연결과 키 번호가 따로인지
- 변형 프리팹 각각이 Play에서 동작하는지: 문 잠금 상태, 스위치로 같은 세트의 문 열기, 자막, 적 호출 소음, 캐비닛 은신
- 벽 길이, 경사로·계단 높이, 기어가는 구멍과 좁은 틈, 열쇠·유인물 값, 깨지는 물건이 길을 막는지, 체크포인트 저장, 표지판 문구
- 키트 퍼즐이 스토리 플래그 없이 자기 ID로 끝나는지, 방 세트 두 개가 각자 셔터를 움직이는지, 컨베이어 탑승·하차, 사운드 루프·환경음·크게 깨지는 소리
- 테스트 맵 자체를 `New Map Starter Set`으로 만들어서, 시작 세트만으로 플레이어·스티치·순찰이 동작하는지

**3단계에서 바뀐 키트 프리팹**

- `Generator Puzzle`, `Wiring Puzzle`: Map_Prototype의 스토리 값(`generator`, `elevator.power`, `belt.up` 등)을 지웠다. 놓은 퍼즐마다 `<자기 ID>.done`으로 끝나고, 배선 실패는 `<자기 ID>.alarm` 신호를 낸다.
- `Sound Loop`: 소리 줄은 놓인 콘텐츠 오브젝트의 자식일 때만 재생된다. 그래서 마커 점 아래에 소리 줄을 둔 구조로 바꿨다. 예전 `Sound Loop`는 혼자 놓으면 소리가 나지 않았다.
- `Breakable`: 깨지는 소리 줄(Break)을 자식으로 갖는다. 값은 `Config/ObjectSounds.json` 기본값과 같다. 반경과 스티치 반응을 이 줄에서 바꾼다.

**기어가는 통로 카메라**

통로(PassageContentComponent, 기어가기)에 들어가면 고정 카메라가 들어온 쪽 입구 뒤 300, 높이 150에 서서 통로 방향(입구와 같은 방향)으로 통로 가운데를 본다. 반대쪽 끝에서 들어가면 그쪽 입구 뒤로 간다. 통로를 돌려 놓아도 카메라가 함께 돈다. 챕터 전용 통로(ChapterContent)는 따로 지정한 카메라를 그대로 쓴다.

**캐릭터 3인칭 카메라 (ThirdPersonCameraComponent)**

`Prefabs/Characters/Player`의 루트에 `ThirdPersonCameraComponent`가 들어 있다. Play는 배치된 플레이어(GameRig 역할 player)에서 이 컴포넌트를 읽고, 그 값이 맵의 GameRules 카메라 값보다 우선한다. 컴포넌트가 없는 플레이어(예: 기존 Map_Prototype의 프리팹이 아닌 플레이어)는 GameRules 값을 그대로 쓰고 아래 편의 기능은 꺼진다. 같은 동작이 필요하면 Inspector에서 컴포넌트를 추가한다.

| 묶음 | 필드 | 설명 |
| --- | --- | --- |
| 구도 | 기본/달릴 때 거리, 어깨 오프셋, 바라보는 높이, 화각/달릴 때 화각 | 카메라 위치와 시야. |
| 조작감 | 따라가는 빠르기, 마우스 반응 빠르기, 올려다보는/내려다보는 한계 | 시점 회전의 반응과 상하 제한. |
| 벽 | 충돌 반경 | 벽에 닿으면 카메라를 캐릭터 쪽으로 당기는 두께. 바닥도 이만큼 띄운다. |
| 벽 | 가는 기둥·소품 무시 (기본 30) | 가로·세로 모두 이 값보다 가는 장애물(기둥, 의자 다리)은 카메라를 당기지 않는다. 0이면 끔. |
| 벽 | 캐릭터 숨김 거리 (기본 45) | 벽에 등을 대어 카메라가 캐릭터 몸 안으로 들어오면 캐릭터를 숨긴다. 0이면 끔. |
| 자동 정렬 | 기다리는 시간 (기본 2초), 빠르기 | 걸으면서 마우스를 놓아 두면 시점이 캐릭터 뒤로 돌아가고 수평에 가깝게 맞춰진다. 캐릭터가 화면 안쪽 기준 60도보다 옆이나 카메라 쪽으로 걸을 때는 돌리지 않는다. 0초면 끔. |

제한: 캐릭터 숨김은 기본 복셀 인형에만 적용되고 애니메이션 캐릭터(Bear 등)에는 아직 적용되지 않는다. 자동 정렬은 온라인 협동에서는 꺼진다. 시야를 가리는 물체를 반투명하게 만드는 기능은 없다.

**사운드 두 종류**

| 종류 | 쓰는 것 | 스티치 |
| --- | --- | --- |
| 환경음 | `Ambient Sound` (SoundEmitterContentComponent): WAV, 음량, 최소·최대 거리 | 듣지 않는다 |
| 게임 사운드 | 콘텐츠 오브젝트 자식의 소리 줄(ObjectSoundEventComponent). Loop 줄은 조건 동안 반복 재생하고, 이벤트 줄(Break, Bump 등)은 그 물체의 소리를 바꾼다 | 이벤트 줄의 반경과 반응으로 듣는다 |

**알려진 제한**

- 프리팹 인스턴스 안에 새 오브젝트를 붙인 프리팹은 저장할 수 없다(엔진 제한). 변형에 필요한 자식(소리 줄, 실행 단계)은 키트 프리팹에 미리 넣어 둔다.
- 퍼즐 완료를 다른 오브젝트에 연결하는 조건은 아직 문자열 ID라서, 세트로 묶어 여러 번 놓으면 연결이 끊긴다. 퍼즐과 문을 묶은 세트는 만들지 않았다.

### 트리거의 실행 과정 편집하기

1. 트리거/스위치에서 발동 이벤트, 대상/신호, 조건과 한 번만 실행 여부를 지정한다. 영역 진입은 Transform과 크기로 수정한다. 조건은 기존 AND/쉼표/부정 조건식을 사용하며 F7 창에서 설명을 확인한다.
2. Inspector에서 **실행 단계 추가**를 켠다. 기존 원문 명령이 있으면 자식 단계로 먼저 가져오고 새 단계를 덧붙인다. 기존 실행 과정을 지우지 않는다.
3. 생성된 자식의 `TriggerActionComponent`에서 실행 순서, 활성 여부, 동작 목록, 대상 컴포넌트, 값, 문구를 편집한다. 대기 → 상태 설정 → 문 열기 → 신호 → 목표 안내처럼 조립한다. 같은 순서는 오브젝트 ID 순으로 정렬되므로 순서값을 구분해서 지정한다.
4. 자식 단계를 삭제하면 해당 동작을 제거하고 활성 체크를 끄면 건너뛴다. 단계 편집을 사용하는 동안 원문 명령 직접 편집은 차단한다. 지원하지 않는 고급 명령은 호환 원문 단계로 유지한다.
5. 부모와 연결 대상을 함께 복사하고 Ctrl+S로 저장한다. Ctrl+Z/Y, 저장 후 재열기, Play/Stop에서 같은 설정을 사용한다. Play 중 실행 상태는 편집 맵에 저장하지 않는다.

지원 동작은 대기·상태·파괴·문/셔터 개폐·잠금 해제·신호·상호작용 활성/비활성·목표/자막·체크포인트·카메라·적 이동/공격/순찰·소음·심장/포효·기존 스토리 단계/층·클리어다. 상호작용 활성/비활성은 이미 생성된 상호작용 대상에 사용한다. 처음부터 비활성인 물체나 임의 정적 오브젝트의 생성/제거 기능은 아니다. 새 적 AI나 새로운 퍼즐 규칙 자체는 게임 컴포넌트 구현이 필요하다.

새 퍼즐은 원본 발전기/벨트 플래그 없이 각각 독립적으로 작동한다. 완료 상태와 성공/실패 신호를 트리거에 연결한다. 퍼즐이 경고할 셔터는 **감시 셔터** 참조로 지정한다. Map_Prototype의 기존 두 퍼즐에는 원래 진행 조건과 완료 신호를 명시적으로 보존했다. 기존 1층/지하 실행기는 계속 `PrototypeMapComponent`의 스토리 모드를 사용한다. 원본 스토리 ID에 의존하지 않는 별도 실험 맵은 `ContentMapComponent` 하나와 GameRules, PlayerStart, 바닥을 배치한다. 현재 적 런타임은 한 번에 한 NPC를 제어하는 프로토타입 구조다.

검증 명령 `--content-authoring-test`는 실제 네이티브 에디터 사본에서 공통 수치, 독립 퍼즐/이동 장치, 아트 보존, 단계 추가, 참조 연결과 계층 복사, Undo/Redo, 저장/재열기, Play/Stop을 검사한다. 원본 스토리 ID가 없는 별도 맵의 시작/목표/영역 이벤트도 검사한다. 자동 검사는 수동 OS 조작 플레이테스트를 대신하지 않으며 LAN 연결 검사는 제외한다.

## 소리 링 표시 설정

Hierarchy에서 `Sound radius`를 선택하고 `SoundRingAppearanceComponent`의 **링 색상**과 **링 불투명도**를 수정한 뒤 맵을 저장한다. 색상 선택기는 기존 Inspector 기능을 사용하며, 설정은 다음 Play 시작 때 적용된다. 기본 색상은 청록색, 불투명도는 0.3이다. Map_Prototype, Map_Overview와 BabyDoll Game 키트 프리팹에 컴포넌트가 포함돼 있다. 이전 맵은 `Sound radius` 루트에 같은 컴포넌트를 추가하면 된다. 컴포넌트가 없는 맵은 `SoundRing.material.json`의 기본값을 쓴다.

게임 전용 `SoundRingSurface.gltf`와 `Shaders/SoundRing_PS.hlsl`이 소리 반경 안쪽에 폭 12cm의 띠를 그린다. 안팎 경계는 같은 농도이고 띠 중앙의 농도는 경계의 22%다. 반경 15cm 미만에서는 폭을 줄여 중심을 넘지 않게 하고, 1cm 미만은 표시하지 않는다. 벽이나 오브젝트에 가려진 부분은 기존 깊이 판정대로 숨겨진다. 소리 전파 판정과 엔진·렌더러·에디터 코드는 변경하지 않는다.
