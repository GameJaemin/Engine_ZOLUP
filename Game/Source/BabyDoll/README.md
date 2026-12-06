# BabyDoll 프로토타입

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

시작 조작: 에디터 Play → `Begin escape`(또는 Game 화면 클릭) → 약 9초 인트로가 끝나면 `S → . → S → .`를 번갈아 눌러 걷는다. 기본 협동 모드에서 `WASD`나 키를 계속 누르는 동작은 보행이 아니다. 한 명이 시험할 때는 `Single player (S / D)`를 선택하고 S와 D를 번갈아 누른다. 상호작용은 협동 모드 T, 싱글 모드 마우스 오른쪽 버튼이다. 마우스 시야를 따라 이동하며 시작방 오른쪽 벽 뒤편의 열린 커튼으로 나간다. 시작 방향도 커튼 너머를 향하도록 맞췄고 화면에 다음 발 키·인트로 대기·커튼 방향을 표시한다.

현재 `Map_Prototype.level.json`에는 제공받은 두 levelmap의 방, 바닥, 벽과 문 개구부, 가구, 은신처, 소모품, 패널 위치를 가져왔다. 1층 기획서와 B1F 상세 기획서를 기준으로 TRG01_01~13, TRG02_01~11의 진행을 연결한다. source levelmap의 원본 사본과 가져오기 결과는 `Game/Content/BabyDoll/LevelDesign`에 보관한다. 원본 PDF/HTML을 수정하거나 실행 스크립트로 취급하지 않는다.

1층은 창고 인트로 → 포토존/방송 → 팸플릿과 엘리베이터 등장 → 라디오 공격 → 화장실 추격/문 닫기 분기와 10회 두드리기 → 캐비닛 통로 → 유리 소리/바리케이드와 지정 테이블 파괴 → 태엽 병아리 → 직원실 내부 레버/감금 → 임시 카드 사용/계단 순서다. 튜토리얼 테이블은 왼쪽에서 들어가 오른쪽으로 나온다.

B1F는 상부 복도/화물 엘리베이터 → 하행 벨트 → 하부 창고 → 커넥터로 시설 전원 복구 → 보안실 마스터 카드/원격 셔터 → 크리처 감금 → 발전기 마우스 추적+타이밍 5회 → 화물 전원 → 5가닥 배선/발 입력 → 상행 벨트의 경고등 5개/크리처 탑승 → 엘리베이터의 머리 절단/하강 → 창고 조명과 다수 크리처 공개 순서다. 시설 전원과 화물 전원, 일회용 임시 카드와 손을 차지하지 않는 마스터 카드 권한은 별도 상태다.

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

공통 수치는 `Game/Content/BabyDoll/LevelDesign/Rules.json`에서 변경한다. 달리기/최소 보행, 층별 배회·추격 속도, 크리처 충돌 반지름, 경로 격자 간격, 유인 장난감 속도, 벨트 속도, 경보 간격, 셔터 파괴 시간, 두드리기 횟수·간격, 구간 사망 도움 기준, 카메라 거리·어깨 오프셋을 제공한다. 수치는 유한한 양수여야 한다. LAN은 맵과 수치가 같은지 검사하므로 두 PC에 같은 콘텐츠를 배포한다.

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
- UI는 `LevelScenarioUi.h`의 임시 ImGui다. 상태/명령 처리와 분리해 향후 엔진 UI로 교체할 수 있다. 한글 사물 이름은 원본 그대로 유지한다. 주요 목표·상호작용·시작 안내·장치 조작법은 한글 이미지 캡션과 벡터 아이콘으로 표시하며, 엔진 폰트 구성을 변경하지 않는다. 지하 장치의 보조 수치/진단 일부는 영어다.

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
- `Rules.json`의 `readableAmbient`, `readableFill`, `interactionFacingAngle`으로 밝기와 정면 상호작용 허용 범위를 조절한다.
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
- 게임 실행은 현재 모니터를 채우는 테두리 없는 전체화면으로 시작한다. F11로 전환하며 `--windowed`로 창 모드 실행이 가능하다. Play 화면은 기본적으로 창을 채우고, Esc 안내의 Editor view로 편집 화면을 다시 볼 수 있다. 종료 시 원래 창 스타일/위치를 복원한다. 이 처리는 모두 Game 코드가 담당한다.
- 추가 검증: `--babydoll-window-test`는 실제 창의 모니터 크기/스타일과 복원을, `--level-scenario-b1-review`는 지하 주요 7개 장면을 확인한다. `--level-scenario-guide-test`는 보안 지도/발전기/배선의 실제 ImGui 데이터와 Play 화면 크기 전환도 검사한다.

이번 지하 개선 검증 로그는 `Intermediate/B1ReadabilityFlow.log`(115개 정상 입력 단계, 엔딩 23), `B1ReadabilityUiTest.log`, `B1Integration.log`, `B1ReadabilityRules.log`, `B1Legacy.log`, `B1Edit.log`, `B1FullscreenTest.log`, `B1ReadabilityReview.log`다. LAN은 `B1NetHost.log`/`B1NetGuest.log`에서 1,441틱·203회 해시 비교 불일치 없음과 최종 상태 수신 확인을 검증했다. 새 중간 출력 폴더 `Intermediate/B1FinalCleanBuild/`로 전체 Release 빌드해 컴포넌트 변경 전 증분 산출물을 제외했다. 화면 캡처와 자동 입력 검증이며 OS 키보드/마우스의 직접 손조작은 별도 확인 대상이다.

1층 캐비닛 역방향 탈출 보정: 도착점이 낮은 통로 볼륨에 걸려 서지 못하면 실제 플레이어 반지름 안에서 바깥쪽으로 짧게 기어 나온다. 이동 전 구간의 낮은 자세 충돌과 도착점의 서기 충돌을 모두 검사한다. 여·남 화장실 연결 캐비닛은 세면대와 겹치지 않도록 이동 앵커의 로컬 Z를 -20cm로 보정했다. 배치 루트와 원본 문서는 유지한다. `--level-scenario-rules-test`의 역방향/벽 차단 재현 검사와 `--level-scenario-test`의 1층 4개 통로 양방향·다중 접근 위치 검사가 재발을 확인한다. 이번 로그는 `Intermediate/CabinetFix*.log`다.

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

- 편집 화면의 **BabyDoll 트리거 표시 (F7)** 창에서 프레임 표시와 전체/1층/지하 필터를 선택한다. 초록 프레임은 실제 진입 영역, 주황은 이벤트 연결 표식, 회색은 비활성 트리거다. 이벤트 표식은 기본적으로 숨기며 **이벤트형도 표시**를 켜서 확인한다. 지하의 이벤트형 트리거를 볼 때 이 옵션을 켠다.
- 프레임을 클릭하거나 Hierarchy에서 `TRG01_`/`TRG02_` 개체를 선택한다. 기존 선택 윤곽선과 F로 초점 맞추기를 그대로 사용한다. Inspector의 `PrototypeTriggerVolumeComponent`를 펼치면 ID, 중심 위치, 전체 크기, 발동 시점/대상/횟수, 활성화, 한 번만 실행 여부를 확인·수정할 수 있다.
- 위치는 기존 Transform 이동 조작 또는 **중심 위치 (로컬 cm)** 로 수정한다. 영역 크기는 **전체 크기**의 X/Y/Z 또는 기존 Transform 배율로 바꾼다. 전체 크기는 반지름이 아닌 각 축의 길이다. 위치와 크기를 바꾸면 프레임과 실제 판정이 함께 바뀐다. 맵의 트리거는 루트 개체다. 부모를 추가할 경우 위치/크기 값은 부모 좌표계 기준이며 부모 배율도 최종 영역에 적용된다.
- 선택한 컴포넌트가 Inspector에 펼쳐져 있으면 F7 창에 조건과 동작의 전체 설명을 줄바꿈해 표시한다. 조건은 모두 충족해야 하는 AND이며 실행 동작은 위에서부터 순서대로다. 알려진 명령과 대상은 한국어로 풀어 쓰고 원문 코드를 함께 보존한다. **조건 코드 편집**과 **실행 코드 편집** 목록에서 한 항목씩 수정하고 Enter로 적용한다. 목록의 추가/삭제 조작도 기존 Inspector를 사용한다. 발동 이벤트 코드와 대상/연결 ID도 수정할 수 있다. 원문 DSL 정의는 `LevelScenarioRuntime.h`의 조건/명령 처리와 기존 트리거 항목을 참고한다.
- `enter`는 플레이어의 실제 영역 진입을 검사한다. `start`, `readClose`, `close`, `signal` 등은 지정 이벤트와 대상/신호가 일치할 때 실행된다. **이벤트형 표식의 위치/크기를 바꾸어도 발동 범위가 생기지 않는다.** 프레임/정보 창에서도 이 차이를 표시한다.
- Ctrl+Z/Y, Ctrl+S와 기존 맵 열기/저장, Play 복사를 재사용한다. 프레임과 편집 안내는 Play에서 숨긴다. 표시 필터는 편집 세션용이며 트리거 활성 상태를 바꾸지 않는다. 개별 프레임 표시 설정은 저장된다.
- Game 소유 `PrototypeTriggerVolumeComponent`가 기존 StaticMesh 선택/윤곽선/Inspector 기능을 사용한다. 각 트리거의 기존 halfExtents를 50cm로 정규화하고 동일한 실제 크기를 Transform 배율에 보존했다. 직접 halfExtents를 고치지 말고 전체 크기 또는 Transform 배율을 사용한다. 보조 메시/머티리얼은 `Game/Content/BabyDoll/TriggerAuthoring`의 공용 자산이며 일반 트리거 편집에서 교체하지 않는다. 기존의 선택하기 어려운 4개 선 자식 대신 루트 프레임 하나를 사용한다.
- `Tools/InstallTriggerAuthoring.py`는 현재 맵에 편집 컴포넌트와 공용 자산을 설치하는 멱등 도구다. 원본 문서를 다시 가져오지 않는다. 전체 가져오기 도구도 마지막 단계에서 같은 설치를 적용한다. 일반 기획 작업에서는 설치/가져오기 도구를 반복 실행할 필요가 없다.
- 검증 명령: `Binaries/v143/x64/Release/SeonEngine.exe --trigger-authoring-test`. 실제 Map_Prototype의 임시 사본에서 네이티브 선택/Inspector, 프레임 경계, 크기·위치·조건·동작 수정, 빈 목록 항목 추가, Undo/Redo, 저장/재열기, Play의 실제 판정과 Stop 복원을 확인한다. 원본 맵을 검사 중 덮어쓰지 않는다. `Intermediate/TriggerAuthoringTest.log`, `TriggerAuthoringBuild.log`, `TriggerAuthoringEdit.log`, `TriggerAuthoringFlow.log`에 결과를 기록했다. 연속 진행 검사는 1층부터 지하 엔딩까지 125단계를 통과했다. `TriggerAuthoring_Frame.rgba`는 네이티브 프레임 렌더 출력, `TriggerAuthoring_Info.json`은 임시 편집 데이터로 선택한 정보 창의 실제 ImGui draw data다. 이 검사는 OS 마우스/키보드의 직접 손조작을 대체하지 않는다.
