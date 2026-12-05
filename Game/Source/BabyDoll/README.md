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

- 원본은 2D cm 좌표다. 1층 엔진 좌표는 `(sourceX-1450, 0, 750-sourceY)`, B1F는 `(sourceX+200, 높이, -650-sourceY)`다. B1F 상부 -640 / 하부 -1280, 최종 창고 -1800은 3D 연결을 위한 편집 가능한 프로토타입 높이다.
- 문 개구부를 원본 치수로 유지하고 크리처 내비게이션 반지름을 28cm로 조정했다. 최종 아트의 폭이 확정되면 이 값과 통과 판정을 함께 재검토한다. 낮은 캐비닛은 크리처 통과를 막는다.
- 플레이어 충돌 반지름은 원본의 좁은 가구 사이에서 접선에 걸리지 않도록 28cm다. `playerRadius`, `investigate1`(160), `investigate2`(320)를 Rules에서 조절한다. 조사 속도에 구형 600cm/s가 섞이지 않도록 층별로 적용한다. 지하 크리처 순찰은 원본 `patrol_hall`의 6개 노드를 `patrol2` 배치로 가져왔다.
- 실제 입력 검사에서 세면대·패널과 겹치던 남자화장실/진열대 창고 통로 끝점, 벽 뒤에 있던 배선 패널 상호작용점, 상자 계단 뒤에 있던 벨트 상행 탑승점을 보정했다. 루트 가구와 벽의 원본 위치는 유지하며, `entryPoint`/`exitPoint`를 편집하면 된다.
- 1층 첫 유리 이벤트 범위는 우회로로 필수 연출을 건너뛰지 않도록 해당 좁은 통로 폭으로 확장했다. 원본 유리 두 지점은 반복 소리 영역으로 남겼다. 유인 인형 10초 등 미정 수치는 배치 값으로 노출했다. B1F 유리 5개는 기존 유리 소리 동작을 적용했다.
- 컷씬은 카메라·자막·게임 상태·임시 메시로 사건을 표현한다. 엘리베이터 이동/머리 절단·솜·군중의 최종 모델·음성·애니메이션은 아트 전달 후 교체할 부분이다.
- UI는 `LevelScenarioUi.h`의 임시 ImGui다. 상태/명령 처리와 분리해 향후 엔진 UI로 교체할 수 있다. 한글 사물 이름은 원본 그대로 유지하고 임시 안내문은 영어를 사용한다.

`Tools/BuildLevelScenario.py`는 원본을 처음 가져온 재현용 도구다. **다시 실행하면 Map_Prototype의 생성 배치를 덮어쓴다.** 일반적인 아트/기획 작업에서는 에디터 맵을 편집하고 이 도구를 다시 실행하지 않는다. 원본 사본은 근거 자료로 보존한다.

### 검증

Release x64 빌드 후 저장소 루트에서 실행한다.

```
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-rules-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-edit-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-test
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-flow-test
Binaries/v143/x64/Release/SeonEngine.exe --babydoll-test
Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-test
```

새 통합 검사는 실제 에디터 Open/Play/Stop, 네이티브 렌더 출력, 등장/라디오까지 AI 경로 이동, 문 분기·두드리기, 파괴·감금·카드·층 이동, 벨트·전원·두 퍼즐·경보·엔딩, 유인 장난감 이동·잡음·일회성 만료, 저장 상태와 LAN 스냅샷 복원을 확인한다. 주요 지점까지의 경로는 실제 바닥/충돌에서 검사하되 문과 이벤트 바리케이드를 연 복사본으로 지형 연결만 확인한다. 진행 검사는 구간별로 플레이어를 배치하고 상호작용을 호출하므로 사람이 처음부터 두 명이서 완주하는 플레이테스트를 대체하지 않는다. 기존 프로토타입 검사는 `Game/Content/BabyDoll/Tests/LegacyPrototype.level.json`의 보존된 원래 맵을 검사한다.

`--level-scenario-flow-test`는 별도의 연속 입력 검사다. 표준 에디터 세션으로 Map_Prototype을 열고 Play 복사본에서 1층 시작→B1F 엔딩까지 80개 이동·상호작용 단계를 진행한다. 테스트가 플레이어/크리처를 순간이동하거나 아이템·진행 플래그를 지급하지 않으며, 무적이나 충돌 비활성화를 사용하지 않는다. 일반 발 입력과 T 상호작용은 `Simulate`로 들어가고 카메라 시야는 검사 운전자가 조절한다. 지도 닫기·셔터 클릭은 실제 UI가 제출하는 intent 큐, 발전기 마우스는 cursor 입력을 사용한다. 정답 상태/게이지/타이밍을 직접 고치지 않는다. 문은 실제 선택·상호작용으로 열고, 경로 계산에서만 열 수 있는 일반 문을 통과 대상으로 고려한다. 연속 루트는 카드 출구를 이용하며 1층 직원실 감금/화장실 문 분기 전체는 단계별 통합 검사가 별도로 확인한다.

이 검사는 OS 키 전달, 에디터 창 포커스와 ImGui의 실제 클릭을 검증하지 않는다. 해당 부분은 에디터 UI를 직접 조작하는 플레이테스트로 확인해야 한다. 이번 세션에서는 컴퓨터 제어 도구가 `CreateProcessWithLogonW failed: 1920`으로 시작되지 않아 직접 UI 플레이 완료로 간주하지 않는다. 통합 검사와 연속 검사의 로그는 각각 `Intermediate/FlowScenarioIntegration.log`, `Intermediate/LevelScenarioFlow.log`에 기록했다.

`--level-scenario-edit-test`는 Play 전 원본 편집 World를 직접 렌더해 `Intermediate/LevelScenario_EditGraybox.rgba`에 저장하고, Play에서 편집용 조명이 꺼지는지와 Stop 후 원래 조명이 유지되는지를 확인한다. 통합 검사는 저장된 시작 위치에서 실제 키 매핑(S/마침표)과 게임 이동·충돌 판정을 거쳐 열린 커튼으로 나가는 항목도 포함한다.

LAN 검사는 별도 프로세스 두 개로 다음을 실행한다. 종료 시 호스트 `final state acknowledged`, 양쪽 `desync=no`, `hashChecks>0`을 확인한다. 호스트 정상 종료 직후 참가자의 `partner disconnected`는 종료 순서상 발생할 수 있다.

```
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-net-test --net-host --net-autotest=12
Binaries/v143/x64/Release/SeonEngine.exe --level-scenario-net-test --net-join=127.0.0.1 --net-autotest=12
```

엔진·에디터·렌더러와 프로젝트 파일은 변경하지 않는다. 신규 헤더는 기존 Game cpp에서 포함하며 맵 데이터와 게임 컴포넌트 등록 경로를 그대로 사용한다.
