# 콘텐츠 프로그래머 인수인계

기준: 2026-12-08 저장소. **맵·프리팹으로 배치와 진행을 만들고, 새로운 동작과 검증만 Game C++에 추가한다.** 처음에는 첫 실행과 구조를 읽고, [프리팹 전체 목록·사용법](ContentPrefabCatalog.md)에서 필요한 부품을 고른다. 이 문서는 현재 작업 방법이며 기획서의 모든 기능이 구현 완료됐다는 뜻은 아니다.

실행 검증에서는 Debug/Release 빌드와 자동 검사 10개가 통과했다. **시작 카메라 거리 검사와 RenderMap 기반 걷기 검사는 실패 상태**이므로 아래의 시작 맵·검증 범위를 구분한다. [실패 원인과 전체 검증 기록](ContentHandoffValidation.md)을 먼저 확인한다.

빠른 찾기: [첫 실행](#1-첫-실행) · [코드 진입점](#3-작업별-시작-위치) · [프리팹 목록](ContentPrefabCatalog.md) · [새 맵 제작](#7-새-맵-제작과-기존-맵-수정) · [상호작용 제작](#8-기능별-콘텐츠-제작-절차) · [트리거·조건](#9-트리거실행-단계id-연결) · [사운드·조명](#10-사운드조명카메라아트) · [코드 확장](#11-새-동작과-저장-필드-추가) · [문제 해결](#12-디버깅과-자주-막히는-문제) · [협업·전달](#14-협업과-작업-완료-전달) · [실행 검증 기록](ContentHandoffValidation.md)

## 1. 첫 실행

1. Windows에서 Visual Studio의 C++ 데스크톱 개발 환경과 vcpkg를 준비한다. 세부 요건은 [빌드 설정](BuildSetup.md)을 따른다.
2. 루트 `SeonEngine.slnx`를 열고 `Debug | x64`로 빌드한다. 기본 F5 실행은 에디터로 시작한다. Map_Prototype을 열고 Play를 누르면 게임 타이틀부터 시작한다.
3. Content Browser에서 `Game/Content/Maps/Map_Prototype.level.json`을 열고 Play를 누른다.
4. 시작 안내에서 **혼자 플레이 [ S / D ]**를 선택하고 **준비됐어요 · 플레이 시작**을 누른다. 약 9초 인트로 뒤 S/D를 번갈아 누르고 오른쪽 마우스로 상호작용한다. 로컬 협동은 **둘이 한 키보드 [ S / . ]**이며 S/Period 교대 보행, T 상호작용이다. 마우스로 시야를 바꾼다. 같은 키를 계속 누르는 동작과 WASD는 이 모드의 보행이 아니다.
5. Stop 후 배치나 수치를 수정하고 Ctrl+S → 다시 Play한다. Play는 편집 월드의 복사본이므로 실행 중 상태를 편집 데이터로 저장하지 않는다.

로컬 시나리오에서 **Esc는 마우스를 해제하고 설정 메뉴를 열지만 게임은 계속 진행한다.** 확실히 멈추려면 에디터 툴바의 Pause, 편집으로 돌아가려면 Stop을 사용한다. 메뉴의 일부 구형 안내 캡션에는 아직 “일시정지” 표현이 남아 있으므로 실제 Pause 버튼과 구분한다. 지도·팸플릿·표지를 읽는 동안의 일시정지는 별도 mapViewPause 규칙이며 온라인은 또 다른 동기화 경로다.

### 명령행으로 빌드·실행 확인하기

VS 2022의 Developer PowerShell을 저장소 루트에서 열고 아래를 실행한다. 일반 PowerShell은 msbuild가 PATH에 없을 수 있다. VS 2026이면 도구 집합 출력 경로를 v145로 바꾼다.

```powershell
msbuild ./SeonEngine.slnx /nologo /m:2 /p:Configuration=Debug /p:Platform=x64
if ($LASTEXITCODE -ne 0) { throw 'Debug build failed' }
msbuild ./SeonEngine.slnx /nologo /m:2 /p:Configuration=Release /p:Platform=x64
if ($LASTEXITCODE -ne 0) { throw 'Release build failed' }
& ./Binaries/v143/x64/Debug/SeonEngine.exe --editor
```

최초 빌드에는 vcpkg 의존성 설치 시간이 포함될 수 있다. 실행 파일만 다른 폴더로 옮기지 않는다. 이번 검증의 설치 도구·사용 구성·실제 실행 결과와 미검증 범위는 [실행 검증 기록](ContentHandoffValidation.md)에 구분해 두었다.

현재 `Map_Prototype`은 **rulesVersion 5의 1F/B1F 스토리 맵**이다. 기존 문서의 “v4”는 기반 게임 규칙 설명도 포함한다. 새 독립 콘텐츠 맵용 `Kit/BabyDoll Game`은 **ContentMapComponent / rulesVersion 6**을 사용한다.

`rulesVersion`은 실행 경로 선택 값이며 기획서의 v5와 같은 버전 번호가 아니다. rulesVersion 4의 `BabyDollV4` 경로와 `PrototypeV4.json`은 2026-12-12에 지웠다. 지금은 5 이상만 받고 모두 `LevelScenario` 경로로 초기화한다. 4 이하인 맵은 준비 단계에서 오류로 거절한다. 실제 분기는 `PrototypeMapComponent::Prepare`와 `BabyDollApplication`의 초기화를 확인한다.

## 2. 폴더와 실행 구조

| 위치 | 역할 |
| --- | --- |
| `Game/Source/BabyDoll/` | 현재 게임 규칙, 상호작용, AI, 시나리오, 콘텐츠 편집 지원과 테스트 |
| `Game/Source/GameMain.cpp`, `GameLaunch*.cpp` | 명령행 해석과 실행 모드 선택 / 역할별 실행 어댑터 |
| `Game/Source/GameComponentRegistration.cpp` | 게임 컴포넌트 등록 진입점 |
| `Game/Content/Maps/` | 실제 편집·저장하는 맵. 기본 작업 대상은 `Map_Prototype.level.json` |
| `Game/Content/Prefabs/` | `Kit`: 기본 기능, `Common`: 조합·변형, `Characters`: 캐릭터, `Level_1F`·`Level_B1F`: 층별 자산 |
| `Game/Content/BabyDoll/` | Config, LevelDesign, Geometry, Materials, Audio, 캐릭터·셰이더 등 게임 자료 |
| `Engine/Source/`, `Engine/Renderer/` | 월드·컴포넌트·자산·물리·오디오 등 공통 기능 / 렌더러 |
| `Editor/Source/` | 공용 에디터와 패널 |
| `Tools/` | 자산 파이프라인 등 보조 도구 |
| `Binaries/`, `Intermediate/`, `Saved/` | 실행 파일, 중간 결과와 로컬 저장 자료. 소스·원본 콘텐츠와 구분한다. |

실행 흐름은 `GameMain → GameLaunch → 공용 에디터 → Play World 복제 → PrototypeMapComponent(ContentMapComponent 포함) → BabyDollApplication`이다. 맵 컴포넌트가 배치와 설정을 모으고, `ContentSceneRuntime.cpp`와 개별 게임 컴포넌트가 Play 객체에 게임 기능을 연결한다. World의 생성·종료는 에디터가 소유한다. 세션은 실행기의 PostPhysics Tick에서 `World::GetInput`으로 갱신되고, 화면과 HUD는 세션 카메라(World 활성 카메라)로 에디터 Game 패널 또는 게임 창에 그려진다.

## 3. 작업별 시작 위치

아래 소스 파일은 별도 표기가 없으면 `Game/Source/BabyDoll/` 기준이다.

| 하려는 작업 | 먼저 수정·확인할 곳 |
| --- | --- |
| 배치·문 잠금·상호작용 거리·대사·이벤트 순서 | 에디터의 맵/프리팹 Inspector. 트리거의 자식 `TriggerActionComponent`로 실행 단계를 조립 |
| 공통 이동·심박·적 속도·카메라 수치 | 맵의 `GameRulesComponent`. 맵 값이 `Config/Prototype.json`보다 우선하며, Player의 `ThirdPersonCameraComponent`는 해당 카메라 값보다 우선 |
| 콘텐츠 타입과 기본값 추가 | `ContentAuthoring.h/.cpp`. 문·은신처 등은 `PrototypePlacementComponent`를 기반으로 한 기능별 타입 |
| 저장 데이터와 Inspector 필드 확장 | `ContentScene.h`의 `ContentItem` → `PrototypeMapComponent.cpp`의 필드 등록 → `ContentFieldViews.h`의 타입별 표시 목록 |
| 배치 데이터를 실행 객체에 연결 | `PrototypeMapComponent.cpp`, `ContentSceneRuntime.cpp`, `ContentSceneState.h` |
| 시나리오 상태·명령·게임 진행 | `LevelScenario.h/.cpp`(상태·직렬화), `LevelScenarioRuntime.cpp`(게임 연결), `LevelScenarioInteraction.h`(상호작용) |
| 시나리오 화면·목표·연출 | `LevelScenarioUi.cpp`, `LevelScenarioGuide.cpp`, `LevelScenarioPresentation.cpp` |
| 플레이어·적·문·은신 동작 | `PlayerMoveComponent`, `StitchBrainComponent`, `DoorComponent`, `HideTableComponent`의 h/cpp |
| 트리거·은신 위치 편집 지원 | `TriggerAuthoring.h/.cpp`, `HidingAuthoring.h/.cpp`, `ContentAuthoring.h/.cpp` |
| 오디오 | `Config/AudioCues.json`, `Config/ObjectSounds.json`, `ObjectSoundAuthoring.h`, `SoundAuthoring.h`. 환경음과 스티치가 듣는 게임 소리는 별도 설정 |

예: 문과 열쇠를 추가하려면 `Common/Doors/Door and Key`를 배치하고 Inspector에서 값을 조정한다. 기존 기능으로 만들 수 없는 상호작용이면 C++ 동작과 편집 필드를 추가하고 프리팹으로 제공한다.

## 4. 콘텐츠·코드 변경 규칙

- **기능과 외형:** 프리팹은 보통 `배치 루트 → 기능 오브젝트 → Art … (replaceable)` 구조다. 기능·ID는 유지하고 Art 자식의 메시·재질을 교체한다. 외형 교체 후 충돌과 통과 공간을 Play에서 확인한다. 아트 크기 기준 충돌 맞추기 기능도 있다.
- **프리팹 영향 범위:** 원본 수정은 전체 인스턴스에 반영되지만 인스턴스 오버라이드가 우선한다. 현재 블록아웃 메시에는 개별 오버라이드가 많다. 원본 아트 적용 절차는 [프리팹 안내](../Game/Content/Prefabs/README.md)를 따른다.
- **참조:** 기존 직렬화 키와 `designID`를 유지한다. 새 연결은 컴포넌트 참조 선택기를 우선 사용하고, 자기 상태·신호는 `$self`를 쓴다. 연결된 오브젝트를 함께 복사한다. 수동 문자열 ID는 복제 후 연결을 직접 확인한다.
- **단위:** 1 unit = 1cm, +Y는 위, +Z는 앞이다. `halfExtents`는 로컬 반 크기다. 자세한 기준은 [좌표계](CoordinateSystem.md)를 본다.
- **새 코드:** 구현은 같은 이름의 cpp에 두고 새 h/cpp는 `SeonEngine.vcxproj`와 `.filters`에 함께 등록한다. `GameMain.cpp`에는 구체 게임·테스트 구현을 넣지 않는다. [Game 코드 규칙](../Game/AGENTS.md), [코드 규칙](Conventions/CodeConvention.md), [경로 규칙](Conventions/PathConvention.md)을 따른다.
- **새 저장 필드:** 타입별 Inspector 표시와 저장 등록을 모두 추가하고, 키트 프리팹 원본에도 필드가 있어야 변형의 오버라이드가 저장된다. `--export-content-prefabs`는 맵이 사용하는 기존 키트를 `[KEEP]`으로 보존하므로 실행 결과와 원본 필드를 확인한다. 기존 프리팹의 내부 ID를 재생성하면 맵 오버라이드가 끊길 수 있다.

## 5. 작업 후 확인

에디터에서 수정 → 저장·재열기 → Play로 동작 확인 → Stop 후 원본 유지 확인을 기본으로 한다. 코드 변경은 실제 빌드와 관련 검증 명령을 수행한다.

저장소 루트에서 실행한다. 아래는 VS 2022 Release 예시이며 VS 2026은 `v145`, Debug 빌드는 `Debug` 경로를 사용한다.

```powershell
$engineExe = './Binaries/v143/x64/Release/SeonEngine.exe'
& $engineExe --content-authoring-test
& $engineExe --component-map-test
& $engineExe --prototype-map-test
```

| 변경 범위 | 관련 검증 명령 |
| --- | --- |
| 편집 필드·참조·실행 단계·저장/재열기 | `--content-authoring-test` |
| 키트·변형·독립 퍼즐·문/열쇠 세트 | `--component-map-test` |
| 기존 맵의 Play 연결·배치·화면·Pause/Stop | `--prototype-map-test` |
| 시나리오 수치 / 진행 | `--level-scenario-rules-test`는 통과. `--level-scenario-test`는 현재 시작 카메라 거리 검사 실패. 상세는 [검증 기록](ContentHandoffValidation.md) |
| LAN | [맵 실행 안내](MapPrototype.md)의 호스트·참가자 검사와 실제 두 PC 연결 |

자동 검증에 더해 실제 조작으로 이동·상호작용·충돌을 확인한다. 이번 문서 보완에서는 빌드와 실제 Play World·렌더러를 사용하는 자동 검사를 실행했다. OS 입력으로 에디터 메뉴를 클릭하는 검증은 사용자 요청에 따라 수행하지 않았다. 범위와 결과는 [실행 검증 기록](ContentHandoffValidation.md)을 본다.

## 6. 먼저 알아둘 제한과 상세 문서

- `Game/Source/BabyDoll/Tools/BuildLevelScenario.py`는 최초 가져오기 재현용이며 다시 실행하면 생성 배치를 덮어쓴다. 일반 작업은 저장된 맵을 편집한다. 구형 `--contents`와 전용 콘텐츠 에디터는 제거됐다.
- 프리팹 인스턴스 내부에 새 오브젝트를 추가한 프리팹은 저장할 수 없다. 변형에 필요한 자식은 키트 원본에 미리 둔다.
- 퍼즐 완료 조건의 일부 연결은 문자열 ID라 세트를 여러 번 배치할 때 수동 확인이 필요하다. 현재 적 런타임은 한 번에 한 NPC를 제어하는 프로토타입이다.
- 새 테스트 맵은 `Common/Start/New Map Starter Set`으로 시작하면 Game·Player·바닥·적 시작·순찰을 함께 준비할 수 있다.

상세 정보는 [BabyDoll README](../Game/Source/BabyDoll/README.md)(현행 편집·스토리·제한), [프리팹 안내](../Game/Content/Prefabs/README.md)(구성·아트 교체), [맵 실행 안내](MapPrototype.md)(Play·LAN), [빌드 설정](BuildSetup.md), [Git 규칙](Conventions/GitConvention.md)을 참고한다. 버전별 기획 문서와 구현이 다르면 현재 맵의 컴포넌트·rulesVersion과 해당 소스를 함께 확인한다.

## 7. 새 맵 제작과 기존 맵 수정

### 새 독립 콘텐츠 맵

1. Content Browser에서 `Game/Content/Maps` 폴더를 열고 타일이 없는 빈 곳을 우클릭 → **새 맵…** → 이름 입력 → **만들기**를 누른다. `.level.json` 확장자는 자동으로 붙는다. Maps 폴더 밖에서는 새 맵 메뉴가 비활성화된다. 생성된 맵 타일을 더블클릭해 연다. 파일 메뉴에는 일반적인 새 맵/다른 이름으로 저장 경로가 없으므로 이 절차를 사용한다.
2. `Common/Start/New Map Starter Set`을 Viewport에 드래그한다. 현재 프리팹은 원점에 생성되므로 루트를 선택해 위치를 조정한다.
3. 세트 안 Game 실행기, GameRules, Player, Player Start, 바닥, Enemy Start, Patrol Route를 확인한다. 실행기(PrototypeMapComponent 또는 ContentMapComponent)는 맵 전체에 **하나만** 둔다. 실행기 오브젝트에 CameraComponent는 필요 없다. 게임 화면은 세션이 만드는 카메라로 그린다.
4. Player Start와 Enemy Start를 유효한 바닥 위에 놓고 순찰 핀을 옮긴다. 바닥을 늘리고 Wall/Block으로 경계를 만든다. 단순 배경 메시는 게임 바닥·길막 판정을 보장하지 않는다.
5. Common의 문·은신처·트리거 등을 배치하고 개별 기능을 확인한다. 독립 퍼즐과 상태는 해당 오브젝트의 `$self` 기준으로 구성한다.
6. 저장·재열기와 Play/Stop을 확인하고, 세트 두 개가 서로의 문·열쇠·셔터를 제어하지 않는지도 확인한다.

Starter Set은 독립 rulesVersion 6 맵의 시작 구성이다. 기존 Map_Prototype의 1F/B1F 스토리·9초 인트로·TRG01/TRG02를 자동으로 가져오지 않는다. 새 맵의 목표·시작 이벤트·영역 이벤트는 직접 추가한다. 이 경로는 `--content-authoring-test`의 원본 스토리 ID 없는 맵과 `--component-map-test`의 Starter Set 기반 맵으로 검증한다. 실제 메뉴 클릭과 드래그 조작은 별도 수동 확인 항목이다.

새 맵에 `Characters/Stitch`를 추가할 때는 BabyDoll Game에 포함된 stitch 역할과 중복되지 않는지 먼저 확인한다. GameRig는 role로 리그를 찾고 일부 자식은 이름으로 찾는다. 루트 표시 이름은 바꿀 수 있지만 role과 코드가 찾는 부품 이름은 유지한다.

### 기존 Map_Prototype

rulesVersion 5의 기존 TRG01/TRG02·스토리 ID·층 전환을 유지하며 인스턴스 위치와 값을 편집한다. Level_1F/Level_B1F 프리팹은 기존 진행에 묶인 role과 ID를 포함할 수 있다. 독립 맵에서 같은 외형만 쓰려면 원본 스토리 연결을 먼저 검토한다. 구형 Gallery나 최초 가져오기 도구를 작업 원본으로 사용하지 않는다.

### 아트 확인만 하는 걷기 맵

BabyDoll Game·배치 Player·걷기 컨트롤러가 없는 맵에 Player Start를 놓으면 별도 Walk Play 경로를 사용할 수 있다. 조작은 WASD/Shift/마우스, R 시작 위치, Esc 마우스 해제다. 협동 교대 입력과 다르다. 엔진 BoxCollider가 하나라도 있으면 유효한 박스 충돌을 사용하고, 없으면 메시 삼각형을 사용한다. 조명·안개·하늘을 게임 기본값으로 바꾸지 않는다. 자세한 조건과 검사는 [BabyDoll README](../Game/Source/BabyDoll/README.md)의 Player Start 걷기 모드를 참고한다.

**현재 RenderMap.json은 미해결 Git 충돌 표식 때문에 로드되지 않는다.** 이를 그대로 시작 맵이나 복사 원본으로 사용하지 않는다. `--walk-mode-test`도 이 파일에 의존해 실패한다. Player Start-only 경로의 이번 실행 검증은 완료되지 않았으며, LV01의 별도 걷기/에디터 Play 통과와 구분한다.

### 어떤 맵을 열지 고르기

| 맵 | 사용 목적·현재 검증 상태 |
| --- | --- |
| `Map_Prototype.level.json` | 1F/B1F 스토리 작업. Play·트리거·은신·엔딩 연속 진행 통과. 시작 카메라 거리 검사는 실패 상태 |
| 새 Starter Set 맵 | 독립 콘텐츠 제작. 생성·저장·재열기·프리팹/참조/동작 API는 자동 검사 통과. 메뉴 클릭·드래그 손조작은 미검증 |
| `RenderMap.json` | 현재 JSON 충돌 표식으로 사용 불가. 충돌 해결 후 재검증 필요 |
| `RenderMap_Restroom_Test.json`, `RenderMap_Restroom_DollFit.json` | 별도 아트·캐릭터 실험 맵. JSON 형식만 확인했으며 이번 Play 검증 대상은 아님 |

## 8. 기능별 콘텐츠 제작 절차

### 문과 열쇠 / 스위치와 문

- 빠른 제작은 `Common/Doors/Door and Key` 또는 `Common/Triggers/Door Switch`를 쓴다. 루트 아래 문·열쇠·스위치를 원하는 위치로 옮긴다.
- 직접 연결할 때 문의 **여는 열쇠 오브젝트**(`requiredKeyObject`)에 Pickup을 지정한다. Play가 쌍마다 1000부터 키 번호를 분리하므로 같은 세트를 여러 번 배치할 수 있다. 참조가 없으면 기존 requiredKeyID 규칙을 사용한다.
- 처음 열림/닫힘/잠김과 `unlockCondition`을 따로 확인한다. unlockCondition이 충족되면 영구 해제 상태를 유지하는 경로가 있으므로 조건을 다시 거짓으로 만드는 것만으로 재잠금된다고 가정하지 않는다.
- 문 외형뿐 아니라 충돌 크기, 열림 회전축/이동, 양쪽 상호작용 거리와 실제 통과 공간을 확인한다. 스위치 동작은 같은 세트의 문을 대상으로 지정한다.

### 은신처와 통로

- Table/Cabinet Hiding Spot을 놓고 진입·숨는·지정 탈출 위치를 바닥 기준으로 맞춘다. 모두 부모 로컬 좌표다. 부모 회전·배율도 적용된다.
- F8 창과 위치 마커를 사용한다. 진입은 파란 화살표, 숨는 곳은 보라 십자, 탈출은 문틀이다. 방향 체크는 앞·오른쪽·뒤·왼쪽이며 마스크 비트는 1/2/4/8이다.
- F8의 초록은 지정 출구 여유, 주황은 대체 출구 가능, 빨강은 막힘이다. 정적 진단이므로 Play의 문 개폐·파괴·이동 물체 상태에서도 확인한다. 마커는 위치를 움직여 편집하고, 마커의 회전·배율로 실제 위치를 설정하지 않는다.
- 은신은 상호작용 유지/해제와 허용 출입 방향을 함께 시험한다. 안전한 출입·바닥을 확보하지 못하면 진입을 거절할 수 있다. 새 모델은 HidingContent와 은신 편집 컴포넌트의 **없는 위치 마커 만들기**로 편집 구성을 준비한다.
- Crawl Passage/Conveyor는 입구·출구와 전체 이동 구간을 비운다. 통로 카메라는 기어들어온 쪽 기준으로 배치된다. 외형에 구멍이 있어도 충돌 상자가 막고 있으면 통과하지 못한다.

### 퍼즐·셔터·방

1. Generator/Wiring Puzzle의 활성 조건, 성공 횟수, 실수 한도, 시간과 판정 값을 조정한다.
2. 완료 상태·성공 신호·실패 신호를 정한다. 기본 독립 퍼즐은 `$self.done`, 배선 실패는 `$self.alarm`이다. 기존 Map_Prototype의 스토리 퍼즐은 전원/벨트 진행 플래그를 별도로 보존한다.
3. 방·셔터·패널은 `Common/Rooms/Room with Shutter and Panel`을 우선 사용한다. 셔터의 소속 방과 패널/퍼즐의 감시 셔터를 참조 선택기로 연결한다.
4. 퍼즐 완료로 문을 열려면 해당 퍼즐의 실제 ID와 완료 조건/신호를 트리거에 연결한다. 완료 조건 중 문자열 ID는 복제 시 자동 재연결되지 않으므로 세트 복제 후 수동 검토한다.
5. 성공뿐 아니라 준비 전 접근, 오답·시간 초과, Esc로 장치 닫기, 경보·셔터 파괴, 재시작도 확인한다. 발전기·배선의 구체 입력은 현행 게임 화면 안내를 따른다.

### 체크포인트·표지판·소품

Checkpoint는 재시작 시 몸이 벽이나 가구에 겹치지 않는 바닥 위치에 둔다. Sign의 문구는 표지판 문구 필드에서 수정한다. Breakable은 파괴 전 길막·후 통과·소리, Noise Prop/Glass Tile은 실제 접촉과 적 반응을 확인한다. 외형 전용 유리·라디오·엘리베이터 아트에는 관련 게임 기능이 자동으로 붙지 않는다.

### 자주 쓰는 필드 사전

| 필드 | 의미·확인점 |
| --- | --- |
| `enabled` | 콘텐츠 활성. 편집 표시 필터와 별개다. |
| `halfExtents` / `collisionOffset` | 로컬 충돌 반 크기 / 중심 보정. 전체 크기와 혼동하지 않는다. |
| `collision` / `soundPassThrough` | 게임 충돌 / 소리 통과 설정. 단순 Art 메시 교체와 독립적이다. |
| `entryPoint` / `hidePoint` / `exitPoint` | 로컬 상호작용·숨기·출구 위치. 은신 마커가 있으면 마커 편집과 같은 데이터를 사용한다. |
| `interactionRadius` | 상호작용 가능 거리. 벽 너머/출구 안전성 보장은 아니다. |
| `activationCondition` / `unlockCondition` | 장치 사용 / 문 잠금 해제 조건. 같은 역할의 필드가 아니다. |
| `completionFlag` / `successSignal` / `failureSignal` | 완료 상태와 성공·실패 이벤트. 지속 상태와 일회 신호를 구분한다. |
| `mechanismSeconds` / `mechanismRadius` | 장치 종류별 시간 / 범위. 유인물·퍼즐·컨베이어마다 해석을 확인한다. |
| `inventoryIcon` | Pickup/Lure를 들었을 때 인벤토리 아이콘 경로. 빈 값은 기본 아이콘을 사용한다. |
| `monsterBlocked` | Room/Area에 적 진입을 막는 설정. 영역을 키우면 적 경로에도 영향을 줄 수 있다. |
| `respawnOffset` | 체크포인트 재등장 보정. 루트 위치와 함께 실제 재시작을 확인한다. |

타입에 필요한 필드만 Inspector에 표시한다. 전체 저장 구조는 `ContentScene.h`, 현재 노출 필드의 정확한 목록은 `ContentFieldViews.h`, 표시 이름·검증은 등록 코드를 기준으로 확인한다. JSON에 값이 있다는 이유만으로 모든 콘텐츠 타입에서 같은 의미로 사용되지는 않는다.

## 9. 트리거·실행 단계·ID 연결

### 영역과 이벤트

| 이벤트 | 발동 의미 |
| --- | --- |
| `start` | 시나리오 시작 이벤트 |
| `enter` | 플레이어의 영역 진입. 현재 Play에서는 엔진 overlap 센서를 사용 |
| `readClose` | 지정 문서/읽기 대상 닫기 |
| `close` | 지정 대상 닫기 이벤트 |
| `signal` | 대상 필드와 일치하는 신호 수신 |

F7에서 트리거 상자(에디터 선)·층 필터·조건/실행 설명을 확인한다. 초록은 진입 영역, 주황은 이벤트 연결, 회색은 비활성이다. 이벤트형은 기본 숨김이므로 **이벤트형도 표시**를 켠다. 이벤트형 표식의 크기를 늘려도 진입 영역으로 바뀌지 않는다. 크기는 PrototypeTriggerVolume의 **전체 크기** 또는 Transform 배율로 편집한다. 기존 정규화된 halfExtents만 직접 바꾸면 표시/판정이 어긋날 수 있다.

### 실행 단계 작성

1. 트리거·스위치에서 이벤트, 대상/신호, 조건, 한 번만 실행 여부를 정한다.
2. **실행 단계 추가**를 켜고 자식 TriggerActionComponent의 실행 동작·대상·값·문구를 편집한다. 기존 원문이 있으면 먼저 호환 단계로 가져온다.
3. 실행 순서는 서로 다른 order 값으로 정한다. 같은 order는 ObjectID 순으로 정렬되므로 우연한 계층 표시 순서에 의존하지 않는다.
4. 단계 비활성은 건너뛰기, 삭제는 동작 제거다. 구조화 단계 사용 중에는 원문 명령 직접 편집이 차단된다. 지원하지 않는 명령은 호환 원문 단계로 보존한다.
5. 연결 대상과 부모를 함께 복사한 뒤 Undo/Redo·저장/재열기·Play/Stop을 확인한다.

사용 가능한 동작은 대기, 상태 설정, 문/셔터 개폐·잠금 해제, 신호, 상호작용 활성/비활성, 자막·목표, 체크포인트, 카메라, 적 이동·공격·순찰, 소음·포효·심박, 파괴, 기존 스토리 단계/층, 클리어 등이다. **상호작용 활성화는 이미 존재하는 대상에 대한 기능**이며 처음부터 비활성인 물체나 임의 오브젝트를 생성하는 기능이 아니다.

### 조건·ID·원문 명령

- 조건은 쉼표로 AND 결합하고 `!flag`로 부정한다. 기존 `chasing`, `fired:TRG01_04`, `playerInside:<방ID>`, `monsterInside:<방ID>` 등의 의미는 F7 설명과 실행기 코드를 함께 확인한다.
- 표시 이름은 사람용이고 `designID`는 실행 참조용이다. 명시 ID를 비우면 안정적인 ID가 만들어지며 **실제 참조 ID**에서 확인한다. 기존 스토리 ID는 바꾸지 않는다.
- `$self`는 자기 오브젝트의 ID로 치환된다. 직접 문자열 ID를 공유하면 여러 배치가 같은 상태를 건드릴 수 있다. 대상 컴포넌트 참조 선택기를 우선 사용한다.
- 원문 명령은 줄마다 하나이고 `|`로 인수를 구분한다. 예: `say|문장`, `wait|1`, `flag|이름|1`, `objective|문장`, `signal|이름`. 자막 인수 안의 `|`와 줄바꿈은 구분자로 해석되므로 피한다. 최종 문법·지원 명령은 `TriggerActionComponent::Line`, `LevelScenario.cpp`, `LevelScenarioRuntime.cpp`의 처리 경로를 확인한다.
- 중복 ID, 없는 대상, 알 수 없는 명령은 Play 초기화 오류의 원인이 된다. 이벤트가 다시 필요하면 triggerOnce와 이미 발동한 상태도 함께 확인한다.

## 10. 사운드·조명·카메라·아트

### 사운드

| 구분 | 편집 위치 | 적 반응 |
| --- | --- | --- |
| 환경음 | Ambient Sound의 WAV·음량·최소/최대 거리 | 듣지 않음 |
| 게임 소리 | 콘텐츠 오브젝트 자식 ObjectSoundEventComponent의 이벤트/Loop·효과음·반경·반응 | 설정된 반경/반응을 사용 |
| 기본 효과음 재생 | `Game/Content/BabyDoll/Config/AudioCues.json` | 듣는 판정 자체와 구분 |
| 사물 기본 소리 규칙 | `Game/Content/BabyDoll/Config/ObjectSounds.json` | 개별 소리 줄의 설정도 함께 확인 |

씬뷰의 스피커 아이콘은 선택용이다. 빨간 원은 스티치가 듣는 반경, 파란 원은 플레이어 최대 청취 거리다. 2D 소리·거리 미지정·Ignore 등의 설정에 따라 원이 없을 수 있다. 원은 소리 줄 오브젝트를 선택했을 때만 보이고, 뷰포트 Show 팝업의 소리 반경으로 원을 끌 수 있다. 아이콘 자체는 소리를 내지 않는다. Loop 소리 줄은 콘텐츠 부모 아래에 유지한다.

L_1F의 라디오는 Hierarchy의 `Reception radio` 아래 `Sound: radio static` / `Sound: radio broadcast`에서 편집한다. `ObjectSoundEventComponent`의 **WAV 교체**가 비어 있으면 효과음 ID의 기본 파일을 쓰고, **음량 배율**은 AudioCues의 음량에 곱한다(0이면 무음). **Loop 재생 조건**으로 재생 시점을 정한다. WAV는 모노 파일을 지정한다. 같은 효과음 ID를 쓰는 여러 소리 줄도 각각 독립적으로 재생한다. Loop는 플레이어에게 들리는 표현용이며 스티치 청각 자극을 만들지 않는다. 음량·WAV·조건은 실행 중에도 읽지만, 편집 맵에 남길 값은 Stop 후 수정하고 저장한다.

조명 잡음은 조명 오브젝트의 `ProximityLightComponent` Inspector에서 **조명 WAV**, **조명 소리 음량**, **조명 소리 최소/최대 거리(cm)**로 편집한다. WAV를 비우면 `Game/Content/BabyDoll/Audio/LampNoise.wav`를 사용하며 교체 파일도 모노여야 한다. 기본 음량은 0.22, 최소 거리는 200cm, 최대 거리는 1400cm다. 최소 거리부터 부드럽게 작아지고 최대 거리에서 무음이 된다. 음량 0으로 해당 조명만 음소거할 수 있다. 최소·최대 거리가 역전되면 반대쪽 값도 조정한다. 기존 맵은 새 필드가 없어도 같은 기본값을 사용한다. 깜빡임·소등·다른 층 음소거는 유지되며, 이 값은 스티치 반응 반경(`Dark Radius`)과 별개다. 수정 후 Ctrl+S로 맵을 저장하고 Play에서 확인한다.

플레이 중 청록 소리 링의 색·불투명도는 `Sound radius`의 SoundRingAppearanceComponent에서 수정하고 다시 Play한다. 이는 표시 설정이며 실제 소리 전파·청각 판정을 바꾸지 않는다.

### 조명·카메라

- ProximityLight는 Light와 같은 오브젝트에 둔다. Radius는 같은 층의 거리, Room은 소속 방 기준으로 소등한다. 방을 못 찾으면 Radius를 사용한다. Base Intensity가 켜진 밝기이고 Flicker Time이 깜빡이는 시간이다. 원본 재질 교체·복귀는 Switch Art Mesh와 Art Off Material을 확인한다. 로그 `[Lamps]`에서 인식된 조명 수를 확인할 수 있다.
- 편집용 graybox 조명은 Play 사본에서만 꺼진다. Stop 후 돌아온다. 편집 화면이 밝다고 Play의 게임 조명도 같은 것은 아니다.
- Player의 ThirdPersonCameraComponent는 GameRules 카메라 값보다 우선한다. 구도·추종·마우스 반응·벽 충돌·자동 정렬을 이곳에서 조절한다. 자동 정렬은 온라인에서 꺼지고 근접 캐릭터 숨김은 기본 복셀 인형에만 적용되는 제한이 있다.
- 은신 카메라는 각 HidingContent의 높이·바라보는 높이·거리·화각에서 조절한다. 일반 이동, 은신, 기어가기, 스토리 컷 카메라는 서로 다른 경로이므로 해당 상태에서 확인한다.

### 모델·애니메이션·문구

- FBX/.blend 변환은 [AssetPipeline](../Tools/AssetPipeline/README.md)을 사용한다. 외부 리소스 `.gltf`와 `.bin`·텍스처를 함께 관리하며 원본 FBX를 엔진에 직접 연결하지 않는다.
- 캐릭터 모델과 역할별 클립은 `Config/Characters.json`에 연결한다. AssetDefinition.json은 변환 도구 메타데이터로 게임이 자동으로 캐릭터 설정으로 읽는 파일이 아니다. 클립 이름·리그·앵커와 관절·발 미끄러짐을 확인한다.
- 현재 기본 Player 모델은 `Game/Content/Characters/Doll/Doll.gltf`다. Characters.json의 커스텀 모델 경로가 있으면 Play에서 `Authored Player model`과 손 앵커를 연결하거나 생성한다. 편집 맵에 복셀 외형이 없거나 Play의 외형 객체 수가 늘었다는 이유만으로 로딩 실패로 판단하지 않는다. 이미 배치된 같은 이름의 모델은 재사용한다. 외형은 Play 사본에 적용되고 Stop으로 폐기된다.
- 자산 경로는 저장소 루트 기준 `/` 구분자다. 예: `Game/Content/.../Doll.gltf`. 하위 자산은 `파일경로|하위이름` 형식이다. glTF 표준 좌표를 cm/왼손으로 미리 중복 변환하지 않는다.
- 아트 교체는 [프리팹 사용법](ContentPrefabCatalog.md)의 절차를 따른다. 캐시된 자산은 디스크 변경이 즉시 반영되지 않을 수 있으므로 저장·재열기 후 필요하면 에디터 재시작으로 확인한다.
- 한글 이미지 캡션 원본은 `Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.json`, 생성 도구는 `Game/Source/BabyDoll/Tools/BuildPlayGuide.py`다. Python과 Pillow, JSON에 지정한 폰트가 필요하다. 저장소 루트에서 `python ./Game/Source/BabyDoll/Tools/BuildPlayGuide.py`를 실행하면 같은 폴더의 PlayGuide.png와 소스의 PlayGuideLabels.h를 생성한다. JSON·이미지·생성 헤더를 함께 확인하고 헤더 변경은 다시 빌드한다. 현재 시나리오 UI는 임시 ImGui이며 최종 엔진 UI 교체 지점은 LevelScenarioUi/Guide/Presentation이다.

## 11. 새 동작과 저장 필드 추가

1. 기존 실행 단계·Kit/Common 조합으로 표현 가능한지 확인한다. 배치·수치·대사·진행 순서는 먼저 데이터로 작성한다.
2. 새 동작을 담당하는 좁은 컴포넌트/함수를 h/cpp에 추가한다. 저장 데이터와 실행 중 상태를 분리하고 World·렌더러 포인터를 콘텐츠 데이터에 저장하지 않는다.
3. 공용 콘텐츠 필드가 필요하면 ContentItem과 해당 직렬화/검증·수집 경로를 수정한다. PrototypeMapComponent의 필드 등록과 ContentFieldViews::Profile의 표시 목록을 함께 추가한다. 표시용 View는 별도 저장 데이터가 아니다.
4. 새 컴포넌트를 해당 등록 함수에 연결하고 `GameComponentRegistration.cpp`의 등록 진입점까지 도달하는지 확인한다. Inspector에 보이는 것뿐 아니라 저장·재열기·Play 수집도 확인한다.
5. 콘텐츠를 실제 동작에 연결하는 ContentSceneRuntime/개별 컴포넌트를 수정한다. 시나리오 명령이면 조건·명령 처리, TriggerAction 변환, 설명 UI와 대상 검증도 함께 확인한다.
6. 새 필드를 사용하는 Kit 원본·Common 변형·필요한 기존 맵의 기본값을 검토한다. 프리팹 원본에 없는 필드는 인스턴스 오버라이드로 보존되지 않을 수 있다. `[KEEP]`된 파일을 포함해 실제 저장 결과를 확인한다.
7. 새 h/cpp를 vcxproj와 filters에 등록하고 실제 빌드한다. 헤더는 선언 중심, cpp는 자기 헤더부터 include, GameMain은 인자 해석/실행 선택만 유지한다. 런타임이 테스트·도구 구현을 include하지 않게 한다.
8. 저장/재열기, Undo/Redo, 복제 참조, 독립 두 세트, Play/Stop, 실패·재시작을 관련 검사로 확인한다. 네트워크 상태에 영향을 주면 호스트 권위 상태·이벤트·해시·스냅샷 반영 범위도 함께 검토한다.

규칙 기본값은 ContentAuthoring의 Rules와 `LevelDesign/Rules.json`, `Config/Prototype.json`, 맵 GameRules, 개별 컴포넌트의 우선 관계를 확인한다. 맵에 GameRules가 있으면 JSON만 바꿔도 적용되지 않을 수 있다. 값 간 관계 검증에 실패하면 초기화 로그의 GameRules 오류부터 해결한다.

## 12. 디버깅과 자주 막히는 문제

| 증상 | 먼저 확인할 것 |
| --- | --- |
| 배치한 프리팹이 안 보임 | 현재 드롭은 원점 생성. 선택 루트 F 초점과 Transform, 현재 맵·층·숨김 상태 확인 |
| Play 초기화 실패 | 실행기 중복, 실행기 Camera, 필수 배치·자산, 중복 ID/없는 참조, GameRules 값 관계와 콘솔 오류 |
| JSON 수치를 바꿔도 그대로 | 맵 GameRules와 인스턴스 오버라이드, Player 카메라 컴포넌트의 우선값 확인 |
| 원본 프리팹 아트가 반영 안 됨 | 인스턴스 Mesh/Material/Art Transform 오버라이드 확인. 필요한 범위만 원본 아트 복원 |
| 트리거가 안 뜸/안 발동함 | F7 이벤트형 표시, 활성/triggerOnce, 이벤트 종류·대상·조건, 영역 높이와 실제 플레이어 진입 확인 |
| 복제 세트가 원본 문을 제어함 | 대상과 부모를 함께 복사했는지, 문자열 ID·공유 상태·수동 완료 조건 확인 |
| 은신 진입/탈출 거절 | F8 공간 진단, 로컬 마커, 허용 방향, 바닥과 실제 충돌·열린 문 상태 확인 |
| 통로 외형은 열렸는데 막힘 | Wall/Block/문 충돌, halfExtents·collisionOffset·출입점과 이동 구간 확인 |
| 소리는 나는데 적 반응이 다름 | 플레이어 감쇠 거리와 적 청각 반경을 구분. 소리 이벤트 반응·우선순위·원본 기본값 확인 |
| Loop 소리가 안 남 | 소리 줄이 콘텐츠 오브젝트 자식인지, 조건·이벤트·cue/WAV 경로 확인 |
| 저장 후 새 필드가 사라짐 | 저장 필드 등록과 Kit 원본 필드 존재·오버라이드 diff 확인. 표시용 View만 추가하지 않았는지 확인 |
| 옮긴 실행 파일에서 자산 로드 실패 | Binaries/<도구 집합>/x64/<구성> 배치와 저장소 상대 경로 확인. exe만 다른 곳으로 옮기지 않음 |
| 손에 잡히는 기능과 WASD가 예상과 다름 | 협동 시나리오, 솔로 개발 조작, Player Start Walk Play 중 어떤 실행 모드인지 확인 |

엔진 Log::Write는 범주와 오류를 표준 출력으로 쓴다. 모든 검사가 자동으로 고정 로그 파일을 만드는 것은 아니다. 필요한 검사는 직접 로그를 남긴다.

```powershell
$engineExe = './Binaries/v143/x64/Release/SeonEngine.exe'
& $engineExe --content-authoring-test *> ./Intermediate/Handoff_ContentAuthoring.log
$testExitCode = $LASTEXITCODE
Get-Content ./Intermediate/Handoff_ContentAuthoring.log -Tail 40
"Exit code: $testExitCode"
```

종료 코드와 PASS/FAIL 내용을 함께 확인한다. README의 과거 로그·캡처·통과 기록은 당시 결과이며 현재 작업 검증 결과로 대신 쓰지 않는다.

## 13. 검증·LAN·생성 도구 구분

| 목적 | 명령/절차 | 성격 |
| --- | --- | --- |
| 은신 편집·마커 | `--hiding-authoring-test` | 관련 자동 검사 |
| 트리거 편집·판정 | `--trigger-authoring-test` | 관련 자동 검사 |
| 시나리오 편집 | `--level-scenario-edit-test` | 관련 자동 검사 |
| 1F/B1F 연속 진행 | `--level-scenario-flow-test` | 진행 회귀 검사 |
| 플레이어 모델·클립 | `--player-character-capture` | 캡처 생성 후 시각 확인 |
| Player Start 걷기 | `--walk-mode-test` | 현재 RenderMap의 충돌 표식으로 로드 실패. 수정 후 재검증 필요 |
| 오디오 | `--babydoll-audio-test` | 미리듣기 도구 |
| Kit/Common 생성 | `--export-content-prefabs` / `--export-kit-variants` | 콘텐츠 파일을 쓰는 명령 |
| 기존 맵 인스턴스화 | `--prefabize-1f` / `--prefabize-b1f` / `--prefabize-rest` | 마이그레이션, 맵/프리팹 변경 |
| 원본 levelmap 가져오기 | `Tools/BuildLevelScenario.py` | 생성 배치를 덮어쓰는 재현 도구 |

각 변경에 맞는 검사를 고르고 최종 수동 Play를 수행한다. 생성·마이그레이션 명령은 단순 확인용으로 실행하지 않는다. 코드 제출 기준은 [Git 규칙](Conventions/GitConvention.md)의 Debug/Release 빌드 가능 상태이며 실제 실행한 구성·명령·결과를 기록한다.

LAN은 동일 빌드·맵·설정으로 두 PC에서 Play하고 Controls / Settings → Online co-op에서 호스트/참가자를 연결한다. 호스트는 게임 계산과 상태·사운드 이벤트 전송, 참가자는 상태 수신과 해시 확인을 담당한다. 입력을 양쪽에서 독립 재실행하는 구조가 아니다. 같은 PC의 두 프로세스 테스트는 방화벽·다른 장치의 오디오/입력·실제 네트워크 환경을 대신하지 않는다. 상세 명령은 [맵 실행 안내](MapPrototype.md)를 따른다.

체크포인트 파일은 Map_Prototype 기준 `Binaries/BabyDollSave/map-prototype-<fingerprint>.json`으로 구분한다. Play 재시작 시 파일을 자동으로 로드하는 것과 게임 내 계속/재시작은 구분한다. 저장·복구에 영향을 주는 변경은 이전 상태, 새 상태, 다른 맵 식별값을 확인하며 개인 저장 파일을 콘텐츠 원본으로 제출하지 않는다.

## 14. 협업과 작업 완료 전달

- 맵·공유 프리팹을 동시에 수정할 때는 대상 파일과 범위를 먼저 맞춘다. 프리팹 원본 하나가 여러 층·변형에 적용될 수 있으므로 새 Common 변형이 적절한지 먼저 판단한다.
- 작업 전후 `git status --short`, `git diff --stat`, 실제 JSON diff로 관련 파일만 바뀌었는지 확인한다. 진행 중인 다른 작업의 코드·맵·설정을 되돌리지 않는다. 전체 맵의 의미 없는 재생성·재정렬을 피한다.
- 자산은 glTF와 외부 bin·텍스처, 재질, 캐릭터 클립 연결, 원본 출처/라이선스 자료를 함께 전달한다. 새 h/cpp는 프로젝트 등록 파일도 포함한다. 실행 파일·중간 캡처·개인 디버거 인자 파일은 콘텐츠 변경과 구분한다.
- 전달 내용에는 **수정한 맵/프리팹, 확인할 위치·대상, 필요한 조작, 기대 동작, 실행한 검사와 결과, 미완료/제한**을 적는다. 새 동작이면 최소 재현 맵 또는 재현 절차를 남긴다.
- 기획서 버전, rulesVersion, 문서상의 구현 기록은 서로 다른 기준이다. 새 요구 사항은 현재 구현과 대조하고, 구현되지 않은 항목을 사용 가능한 기능으로 안내하지 않는다. 진행 중인 v5 검토는 [v5 작업 목록](BabyDollV5작업목록.md)을 참고하되 체크 상태·수치가 현재 변경을 모두 반영하는지 소스로 다시 확인한다.

처음 맡는 작업의 완료 예시는 “새 테스트 맵에서 Starter Set으로 실행 → 문/열쇠와 자막 트리거 배치 → 두 세트 복제 후 참조 독립성 확인 → 저장·재열기·Play/Stop → 관련 검사 로그와 재현 절차 전달”이다. 여기까지 진행하면 배치·참조·실행·저장 경계를 한 번씩 확인할 수 있다.
