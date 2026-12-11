# 스티치 출입 제한 설계 (화장실 · 카드키 문)

작성일: 2026-12-11 · 상태: 설계 확정, 구현 전

## 0. 목표와 확정 규칙

| # | 규칙 |
|---|---|
| R1 | 스티치는 화장실(여·남, 칸 포함)에 어떤 상태·어떤 제어권에서도 들어가지 않는다. 플레이어는 자유롭게 드나든다. |
| R2 | 카드키 문은 플레이어가 한 번 열기 전까지(`unlockedOnce`) 스티치에게 벽이다. 한 번 열린 뒤에는 보통 문과 같다(현행 유지). |
| R3 | 추격 중 플레이어가 화장실로 들어가면 스티치는 입구 앞에서 `barrierWaitSeconds` 기다린 뒤 순찰로 돌아간다. |
| R4 | 화장실 안 소리는 입구 앞까지만 조사한다(의심 흐름: 듣기 → 둘러보기 → 포효 → 순찰). |
| R5 | (기획 v5 5.0·5.1.3 유지) 화장실 입구 문은 일반 문이다. 의심·추격 중 닫혀 있으면 두드려 2번째에 부수지만, 부서진 뒤에도 안으로는 들어가지 않는다. 칸 문은 구역 안쪽이라 스티치가 손대지 않는다. 1층 튜토리얼 노크 분기(TRG01_07)가 이 동작을 쓴다. |
| R6 | 입구 문턱에서는 잡힐 수 있다. 화장실 안쪽 깊이 들어가야 안전하다. |
| R7 | 화장실 안 미끼는 스티치를 입구까지 부르고, 한 번 조사한 뒤에는 그 미끼 소리를 무시한다. 미끼는 부서지지 않는다. |

원칙: **"스티치가 못 지나가는 곳"을 한 곳(`StitchAccess`)에서만 정하고, 스티치를 움직이는 모든 코드가 그 결과를 쓴다.**

## 1. 현재 문제

판단이 세 곳에 흩어져 기준이 다르다.

| 위치 | 현재 기준 |
|---|---|
| `FilterScenarioPatrol` (ScenarioStitchActors.cpp) | 보통 닫힌 문 = 열 수 있음 |
| 이동 길찾기 (BabyDollApplication.cpp, `navigation` 복사본) | 순찰 중 닫힌 문 = 벽, 의심·추격 중 부술 수 있는 문 = 없음 |
| 문 반응 (`UseScenarioDoor`, `StepCardDoorWait`) | 문 중심 185cm 안의 모든 문 |

결과:
- 순찰 지점은 남았는데 경로가 비어 화장실로 오지 않는다.
- 입구를 지나며 경로와 무관한 칸 문(입구에서 약 1m)을 열거나 두드리다 멈춘다.

경보 추적, 스크립트 `move`, 두드리기는 두뇌 길찾기를 거치지 않아서 같은 규칙이 적용되지 않는다.

## 2. 출입 금지 구역 — 이미 구현됨 (`AreaContentComponent.monsterBlocked`)

구현을 시작하며 확인한 결과, 이 단계는 이미 있다. 새 컴포넌트를 만들지 않고 기존 기능을 쓴다.

- 에디터: 방 영역(`AreaContentComponent`, role `room`)의 `monsterBlocked` 체크("방 / 스티치 진입 금지 (플레이어만 들어감)")
- 런타임: `ComposeSpace`(ContentSceneRuntime.cpp)가 모든 배치 장애물 뒤에 `{passHeight 200, blocksSound false}` 장애물로 `space`에 넣는다.
- 1층 배치: 여자화장실 `L1:itf5x56m2wdcn`, 남자화장실 `L1:scqt0b1i2weh7`(각 750×375). 입구 문과 칸 문 6개가 모두 구역 안에 있다.

### 2.1 입구 앞 지점: 저작 없이 계산

별도 지점을 배치하지 않는다. 금지 구역 안에 있는 문 중 구역 경계에 걸친 문(입구 문)마다, 두드리기 위치(`knockPoint`)와 같은 식으로 문 두께 + 스티치 반경 + 12cm만큼 **구역 바깥쪽**으로 민 점을 입구 앞 지점으로 쓴다. 포기 신호는 `noentry.giveup`으로 고정한다.

### 2.2 충돌 특성

`space`에 직접 들어가 있으므로(복사본이 아님) 다음이 모두 맞는다(표의 250은 실제 값 200으로 읽는다).

| 대상 | 결과 | 근거 |
|---|---|---|
| 플레이어(120cm, 기기 75cm) | 통과 | `IsFree`: `height <= passHeight`면 무시 |
| 스티치(296cm) | 막힘 | 같은 조건 |
| 길찾기 격자 | 구역 안 노드가 사라지고 바깥과 끊김 | 격자 생성이 `IsFree(…, 296)` 사용 |
| 카메라 | 영향 없음 | `CameraDistance`가 `passHeight > 0` 무시 |
| 소리 | 영향 없음 | `HearingComponent`가 `passHeight > 0` 무시 |
| 잡기 판정 광선 | 영향 없음 → 문턱에서 잡힘(R6) | `CameraDistance` 사용 |

`navigation` 복사본이 아니라 `space`에 넣으므로, 경보 추적·스크립트 이동·두드리기 이동도 따로 손대지 않아도 들어가지 못한다.

## 3. `StitchAccess` (새 파일 `StitchAccess.h/.cpp`)

매 프레임 한 번 만든다. 입력: `space`, `contentScene->gameplay`, `levelScenario`, 금지 구역 목록, 스티치 상태.

```cpp
class StitchAccess {
public:
  // R2 + 기존 규칙. 스티치가 절대 열거나 부수지 못하는 문.
  bool Blocks(const ContentGameplayBinding& door) const;
  //   keycard && !unlockedOnce && !broken
  //   || monsterCannotOpen
  //   || 닫힌 방화셔터
  //   || 문이 금지 구역 안쪽에만 있음 (칸 문 6개)
  //   ※ 구역 경계에 걸친 입구 문(toilet.f/m)은 Blocks가 아니다: 두드리고 부술 수 있다(R5).

  bool InNoEntry(const Vector3& point) const;
  // 목적지가 금지 구역 안이면 같은 층의 가장 가까운 입구 앞 지점으로 바꾼다.
  Vector3 Project(const Vector3& goal) const;

  // 길찾기 공간. 모든 상태가 같은 기준을 쓴다.
  //   Blocks(door)                         → 닫혀 있으면 벽
  //   잠긴 보통 문 && 순찰 중               → 벽 (순찰 중엔 잠긴 문을 열지 않음)
  //   그 밖의 문                            → 없는 셈 (도착하면 열거나 두드림)
  GameplaySpace Navigation(StitchState state) const;

  // 문 반응 대상. 185cm 반경 대신 "지금 경로가 지나는 문"만.
  bool OnPath(const ContentGameplayBinding& door, const std::vector<Vector3>& path,
              const Vector3& position) const;
  bool CanUse(const ContentGameplayBinding& door, …) const { return !Blocks(door) && OnPath(…); }
};
```

`OnPath`: 현재 위치부터 경로 앞 두 구간까지의 선분이 문 상자(스티치 반경만큼 키운 것)와 겹치는지 본다. 문과의 거리는 185cm 안이어야 한다(현재 반응 거리 유지).

### 3.1 바꿀 사용처

| 사용처 | 변경 |
|---|---|
| `FilterScenarioPatrol` | 자체 문 규칙을 지우고 `Navigation(Patrol)`로 도달 가능 지점만 남긴다. 구역 안 순찰 지점은 자동으로 빠진다. |
| `BabyDollApplication` 두뇌 호출부 | `navigation` 만드는 반복문을 `Navigation(state)`로 바꾼다. 두뇌에 넘기기 전 `destination`을 `Project`로 보정한다(§4). |
| 문 반응 반복문(185cm) | `CanUse`인 문만 `UseScenarioDoor`로 넘긴다. |
| `UseScenarioDoor` | 첫 검사를 `Blocks`로 통일한다. |
| 문 닫힘 → `StartScenarioKnock` (LevelScenarioRuntime.cpp `wasOpen` 분기) | `!Blocks(door)`일 때만 두드린다. 화장실 입구 문은 현행대로 두드린다(R5). |
| 스크립트 `move`의 문 강제 열기 | `!Blocks(door)`인 문만 연다. |

## 4. 목적지 보정

`StitchBrainComponent`는 레벨 지식을 갖지 않게 둔다. 보정은 호출부에서 한다.

- 두뇌에 `std::function<Vector3(const Vector3&)> goalFilter`를 하나 추가한다. 소리로 `destination`을 정하는 지점(`destination = sound.position`)과 순찰 지점 계산에 적용한다.
- 호출부는 `access.Project`를 넘긴다.
- 보정된 목적지에 도착하면 기존 흐름대로 의심 → 듣기 → 둘러보기 → 포효 → 순찰이 된다(R4).
- 숨은 상태의 심장 소리 규칙은 그대로 둔다.

## 5. 제어권

### 5.1 우선순위

지금은 여러 플래그로 흩어진 "두뇌 밖 행동"을 하나의 제어권으로 고른다.

```
Script  >  Knock  >  AlarmPursuit  >  BarrierWait  >  Brain
```

| 제어권 | 판정(현행 플래그) | 이번 변경 |
|---|---|---|
| Script | `scriptMonster` | 문 강제 열기만 `Blocks` 적용 |
| Knock | `!knockID.empty()` | 두드리기 시작 조건에 `!Blocks` |
| AlarmPursuit | `alarmTime > 0 \|\| alarm.pursuit` | 변경 없음(`space`의 금지 구역이 막음) |
| BarrierWait | `doorWaitID` | §5.2로 일반화 |
| Brain | 나머지 | `Navigation`, `Project` 적용 |

1단계 구현에서는 상태 저장 방식을 바꾸지 않는다. `StitchControl CurrentControl()` 함수 하나가 기존 플래그에서 우선순위대로 값을 골라, 프레임 갱신의 분기를 한 곳에 모은다. 저장/체크포인트 포맷은 바뀌지 않는다.

### 5.2 BarrierWait (`StepCardDoorWait` 일반화)

시작 조건(두뇌가 순찰이 아닐 때, 같은 층):
- (a) `Blocks`인 닫힌 문이 `barrierWaitRadius`(기존 `cardDoorWaitRadius`, 250) 안에 있고, 플레이어가 그 문 반대편에 있다. ← 현행 카드키 문 대기
- (b) 플레이어가 `InNoEntry`이고, 스티치가 입구 앞 지점에 도착했다. ← 새로 추가, R3

동작: 그 자리에서 대기 → `barrierWaitSeconds`(기본은 기존 `cardDoorWaitSeconds` 3초) 뒤 `chase` 플래그를 끄고 순찰로 돌아간다. 신호는 (a)면 `carddoor.giveup`, (b)면 구역의 `giveUpSignal`이다.

끝나는 조건: 플레이어가 스티치 쪽으로 나오거나(구역 밖), 문이 열린다. 그러면 바로 두뇌로 돌아간다.

## 6. 미끼 (R7)

- `LevelDesign::Lure`에 `bool unreachable = false`(저장 대상)를 추가한다.
- 미끼가 금지 구역 안에서 소리를 내면 목적지는 입구 앞이 된다(§4).
- 스티치가 그 미끼 때문에 입구 앞에 도착해 듣기를 시작하면 `unreachable = true`로 둔다.
- `unreachable`인 미끼 소리는 스티치 청각에서 뺀다(소리 재생은 그대로).
- 미끼 부수기(130cm) 규칙은 그대로라서, 구역 안 미끼는 부서지지 않는다.

## 7. 불러올 때 검증

레벨을 불러올 때 다음 중 하나라도 해당하면 `LevelScenario` 오류 로그를 남기고 실패시킨다.

- 순찰 경로 점, `monster.1/2` 시작점, `spawn`/`move` 지점, 경보 위치가 금지 구역 안에 있다.
- 입구 앞 지점이 구역 안에 있거나 같은 층 격자에서 닿을 수 없다.
- 구역이 `approachPoints` 없이 배치됐다.

## 8. 테스트 (`LevelScenarioTests` / `LevelScenarioFloorTests`)

| 테스트 | 확인 |
|---|---|
| 화장실 안 소리 | 입구 앞까지 오고 구역 안 좌표에 한 번도 들어가지 않음 |
| 칸 문 무시 | 입구를 지나는 순찰·추격에서 칸 문 상태가 바뀌지 않고 `Hold`도 없음 |
| 화장실로 도망 | 입구 앞 대기 → `barrierWaitSeconds` 뒤 순찰, `noentry.giveup` 신호 |
| 입구 문 닫기 | 추격 중 닫으면 2번째 두드림에 부서지고(현행 테스트 유지), 부서진 뒤 입구 앞 대기 → 포기 |
| 문턱 잡기 | 구역 경계 안쪽 `catchDistance` 안 플레이어는 잡힘 |
| 미끼 | 구역 안 미끼에 한 번만 반응하고 이후 무시, 미끼는 부서지지 않음 |
| 카드키 문 | 열리기 전엔 모든 제어권에서 통과 불가, 열린 뒤엔 보통 문 규칙(두드리기 10회) |
| 우회 경로 | 경보 추적·스크립트 `move`가 구역을 지나는 목표여도 들어가지 않음 |
| 순찰 일관성 | `FilterScenarioPatrol`이 남긴 지점은 모두 순찰 상태 `Navigation`에서 경로가 있음 |

## 9. 작업 순서

1. ~~금지 구역 컴포넌트·장애물·1층 배치~~ — 이미 구현됨(§2). 입구 앞 지점은 2단계에서 계산.
2. ~~`StitchAccess` 작성과 연결~~ — 완료(2026-12-11). `BabyDollApplication`의 `StitchDoorBlocked` / `InStitchNoEntry` / `StitchNavigation` / `StitchDoorOnPath`(ScenarioStitchActors.cpp)로 구현했고, 순찰 필터·두뇌 길찾기·문 반응·문 닫힘 두드리기·`UseScenarioDoor`·스크립트 이동 문 열기에 연결했다.
   - 경로 위 문 판정은 경로 앞 3구간과 **경로 끝 → 목적지** 구간까지 본다. 플레이어가 화장실 안에 있으면 경로가 입구 앞에서 끝나는데, 이때도 입구 문을 두드려야 하기 때문이다(R5). 경로가 비었거나 지금 두드리는 문이면 예전처럼 185cm 규칙을 쓴다.
   - 문 양쪽 점은 문 원점이 아니라 그 층 바닥 높이로 잡는다(문 원점이 문 가운데 높이인 맵이 있다).
   - `StepCardDoorWait`는 아직 바꾸지 않았다. 칸 문까지 넣으면 `carddoor.giveup` 신호가 화장실에서도 나가므로 4단계(BarrierWait)에서 신호를 나눠 처리한다.
   - 검사: `--level-scenario-floor-test`에 5개 항목 추가, 전부 통과. 테스트 맵(Map_Prototype)에는 칸 문이 없어 칸 문 판정은 L_1F 데이터로 따로 계산해 확인했다(칸 문 6개 막힘, 입구 2개 두드릴 수 있음).
3. ~~두뇌 `goalFilter` 추가~~ — 완료(2026-12-11). `StitchBrainComponent::SetGoalFilter`, `BabyDollApplication::StitchApproach`.
   - 보정은 **걸어갈 목표**에만 적용하고 `destination`(들은 소리·쫓는 대상)은 그대로 둔다. 그래야 경로 끝 → 목적지 구간 검사로 입구 문을 계속 두드린다(R5).
   - 입구 앞 지점은 **목표가 들어 있는 방의 입구**에서만 고른다. 두 화장실이 붙어 있어 다른 쪽 입구가 더 가까울 수 있기 때문이다.
   - 시나리오 스티치(`InitializeScenarioStitches`)에만 연결된다. 경보 추적·스크립트 이동은 저작한 지점으로 가므로 7단계 검증에서 다룬다.
   - 검사: 층 테스트 2개 추가(입구 앞 지점 계산, 의심 상태 스티치가 입구 앞에서 듣기 시작하고 안에 들어가지 않음), 통과.
4. ~~제어권 정리, BarrierWait 일반화~~ — 완료(2026-12-11).
   - `BabyDollApplication::CurrentStitchControl()`(Hidden > Script > Knock > AlarmPursuit > BarrierWait > Brain)을 추가하고, `aiEnabled`는 이 값이 Brain일 때만 켠다(기존 조건과 같은 결과). 각 제어권의 갱신 코드 자체는 옮기지 않았다.
   - `StepCardDoorWait` → `StepBarrierWait`. 카드키 문 대기는 그대로 두고, 화장실 대기를 추가했다. 조건은 플레이어가 금지 구역 안(같은 층)에 있고 스티치가 그 방 입구 앞 지점에서 `noEntryWaitRadius`(기본 60cm) 안에 있을 때다. 대기 시간은 `cardDoorWaitSeconds`를 같이 쓰고, 포기 신호는 `noentry.giveup`이다.
   - 대기는 Brain 또는 BarrierWait 제어권일 때만 시작한다(스크립트·두드리기·경보 추적 중에는 시작하지 않음).
   - `noEntryWaitRadius`는 GameRules 항목으로 등록하지 않았다(기본값만 사용). 필요하면 Rules에 추가한다.
   - 알려진 동작: 화장실 안에서 플레이어가 계속 소리를 내면 포기 → 다시 추격 → 입구 대기가 반복될 수 있다.
   - 검사: 층 테스트 1개 추가(입구 대기 시작, 플레이어가 나오면 대기 해제, 시간이 지나면 순찰 복귀와 `chase` 해제), 통과.
5. ~~미끼 `unreachable`~~ — 완료(2026-12-11).
   - `LevelDesign::Lure::unreachable`(저장됨). 미끼가 금지 구역 안에 있고, 의심 상태 스티치가 그 미끼를 목적지로 둔 채 입구 앞에서 이동을 멈추면(듣기 등) 켠다.
   - 켜진 미끼는 청각 자극(`hearing->Emit`)을 내지 않는다. 소리 재생(큐)은 그대로다.
   - 금지 구역 안 미끼는 130cm 파괴 규칙에서 뺀다. 입구 앞 지점에서 미끼까지가 130cm 안이라 벽 너머로 부수는 문제를 막는다.
   - 체크포인트: 미끼 항목이 5칸 → 6칸이 됐다. 예전 5칸 저장도 그대로 읽는다.
   - 검사: 층 테스트 3개 추가(미끼 존재, 화장실 미끼가 unreachable이 되고 부서지지 않음, 저장 roundtrip), 통과.
6. ~~불러올 때 검증~~ — 완료(2026-12-11). `BabyDollApplication::ValidateStitchAccess()`를 `InitializeScenario`에서 스티치 초기화 직후 호출하고, 실패하면 레벨 불러오기를 실패시킨다(문제마다 `LevelScenario` 오류 로그).
   - 검사 대상: 모든 순찰 경로 점, `monster.1/2`, 트리거 단계의 `spawn|`·`move|`·`patrol|지점목록`, 경보 장치(`generator`·`convpanel` 역할, `belt.panel`).
   - 입구 앞 지점: 고정 지점 대신 `StitchEntranceSpot`이 문 바로 바깥부터 바깥쪽(최대 100cm)·옆(±30cm)으로 옮겨 가며 스티치가 설 수 있는 자리를 찾는다. Map_Prototype의 `toilet.f` 입구 옆 소품(40×40cm)이 원래 지점을 막아 검증에서 발견됐다. 자리를 못 찾으면 검증 오류다. 3단계 목적지 보정과 4단계 대기도 이 지점을 쓴다.
   - 금지 구역에 입구가 없는 방(B1F 등)은 오류가 아니다(보정 대상이 없을 뿐).
   - 검사: 층 테스트 3개 추가(현재 맵 통과, 순찰 점 존재, 화장실 안으로 옮긴 순찰 점이 검증 실패), 통과. 테스트 맵·1층 맵(`--game-start-test`)·전체 흐름(`--level-scenario-flow-test`) 모두 검증 오류 없이 불러온다.
7. 테스트, 1층 실제 플레이 확인 — 테스트 보강·실행 확인 완료, 직접 플레이 확인 남음(2026-12-11).
   - `--game-start-test`에 실제 1층(L_1F_Exhibition) 검사 3개를 추가했다(통로 검사 바로 뒤, "player walks on 1F" 앞).
     - 1층이 불러올 때 검증을 통과함
     - 칸막이 문 6개가 모두 스티치에게 막힘
     - 화장실 입구 2개(`toilet.f`, `toilet.m`) 모두 바깥에 설 자리가 있고, 화장실 안 목표는 그 자리로 보정됨
   - 실행 결과: 세 검사 모두 통과. 1층 칸막이 문 6개 모두 막힘, 입구 2개의 바깥 자리는 `toilet.f` (-1529, 1535), `toilet.m` (-1529, 1936).
   - 칸막이 문은 맵에 `toilet.f.stall1` 같은 designID가 있지만 실행 중에는 `content.<id>`로 불러와진다. 그래서 검사는 이름 대신 "화장실 방 안에 선 문"으로 찾는다. 스티치 규칙(R5)은 이름이 아니라 위치로 판정하므로 동작에는 영향이 없다.
   - 한때 테스트가 비정상 종료됐던 것은 동시 빌드로 깨진 빌드 산출물(PDB) 때문이었다. 전체 재빌드 후 사라졌다.
   - 직접 플레이 확인 목록(1층):
     1. 화장실 안으로 숨기: 추격 중 스티치가 입구 앞에서 멈춰 기다리다가(약 3초), 순찰로 돌아가는지. 문 안쪽으로 몸이 들어오지 않는지.
     2. 화장실 입구 문 닫고 숨기: 스티치가 입구 문을 두드리고, 두 번째에 부수지만 들어오지는 않는지(R5).
     3. 칸막이 문: 스티치가 칸막이 문을 열거나 두드리지 않는지.
     4. 화장실 안에 미끼(라디오 등) 던지기: 스티치가 입구까지만 와서 듣고, 그 뒤에는 그 미끼에 다시 끌려오지 않는지. 미끼가 부서지지 않는지.
     5. 화장실 근처를 지나는 순찰·추격: 입구 문 때문에 걸려 멈추는 일(이번 작업의 원래 문제)이 없는지.
     6. 카드키 문: 열기 전에는 스티치가 그 문 앞에서 기다리다 포기하고, 플레이어가 한 번 연 뒤에는 통과하는지.
     7. 위 상황 내내 프레임이 끊기지 않는지.

### 9.1 컷신 건너뛰기 수정 (2026-12-11)

- 증상: 팸플릿 컷신(TRG01_04)을 건너뛰면 스티치가 유리 엘리베이터 안 출발 지점(라디오에서 약 13.7m)에 멈춘 채 그 자리에서 라디오 공격 동작을 했다.
- 원인: 건너뛰기는 대본 이동을 한 번에 시뮬레이션한다(`placeMonster`). 정상 재생 때는 막히면 근처의 허용된 문(잠긴 엘리베이터 문)을 여는데, 건너뛰기 쪽에는 그 처리가 없었다. 이번 출입 제한 작업 전부터 있던 문제다(HEAD에도 같음).
- 수정(`LevelScenarioRuntime.cpp`):
  - 경로가 없으면, 스티치가 지날 수 있는 185cm 안의 문(`StitchDoorBlocked`가 아닌 문)을 바로 끝까지 열고 경로를 다시 찾는다. 열 문이 없으면 멈춘다.
  - 탁자 위 목표(라디오)는 정상 재생처럼 바닥 높이로 맞춘다.
- 검사(`--game-start-test`, 실제 1층): 건너뛰어도 라디오 18cm 앞까지 가서 공격하고, 이어지는 포효·순찰로 8초 동안 820cm를 걸어 간다.

### 9.2 홀 라디오와 부서지는 소리 (2026-12-11)

- 홀 라디오(TRG01_04): `attack|radio.target`(대본이 스티치를 잡아 둔 채 끝없이 내리치기)을 `break|radio.target` → `patrol|1f.hall`로 바꿨다. 스티치가 라디오에 도착하면 한 번에 부수고, 자기 AI로 홀을 순찰하다 플레이어를 보면 쫓는다. `radio.attack` 신호는 그대로라 TRG01_05/06은 전처럼 이어진다. 1층 맵과 테스트 맵 둘 다 고쳤다.
- `1f.hall` 순찰 경로(1층 맵): 기존 `hall.route` 한 점에 `hall.east`(100, 2800), `hall.north`(-450, 3800), `hall.west`(-1300, 2900)를 더해 안내 데스크 둘레를 돈다. TRG01_06도 이 경로를 쓴다.
- 튜토리얼 난이도: 라디오 뒤 스티치가 자유롭게 움직여, 화장실로 가는 플레이어가 들킬 수 있다(기획 결정). 테스트 맵의 튜토리얼 흐름 봇은 이 때문에 화장실 앞에서 잡힌다.
- 부서지는 소리: `ScenarioBreak`가 라디오는 `radio`, 유인 인형은 `lure` 종류의 "Break" 행(`Config/ObjectSounds.json`)으로 소리를 낸다. 행은 큐 `radio_break`/`lure_break`(`Config/AudioCues.json`)를 쓰고, 스티치는 이 소리를 듣지 않는다(Ignore). 물건 자리에서 나고, 이미 부서진 라디오·인형은 다시 소리 내지 않는다. 소리 파일은 Kenney Impact Sounds(CC0)로 만들었다(`Audio/README.md`, `Tools/AssetPipeline/MakeBreakSounds.py`).

## 10. 성능 제약 (프레임 드랍 방지)

- **런타임에 격자를 다시 만들지 않는다.** 격자 키는 영구 장애물의 켜짐 여부와 개수를 포함하고, 동적 장애물(`navigationDynamic`)의 켜짐 여부는 포함하지 않는다.
  - 금지 구역 장애물은 `ComposeSpace`에서 이미 영구 장애물로 들어가고, 격자 미리 만들기에 포함된다.
  - `StitchAccess::Navigation`은 문·셔터(동적 장애물)의 `enabled`만 바꾸고, 장애물을 더하거나 빼지 않는다.
- **카드키 문을 열면** 동적 키가 바뀌어 경로 캐시만 비워진다(격자는 그대로). 같은 프레임에 `FilterScenarioPatrol`이 순찰 지점마다 A*를 돌리는 비용은 현행과 같다. `ScenarioPerformance`의 `Path`/`Search` 수치로 측정하고, 튀면 지점 검사를 여러 프레임에 나눈다.
- **`StitchAccess`는 프레임당 한 번** 만든다. `GameplaySpace` 복사는 현행 `navigation` 복사 1회를 대체하며 늘리지 않는다.
- `OnPath`는 같은 층·185cm 안의 문만 선분-상자 검사하고, `Project`는 상자 포함 검사뿐이다.

## 11. 위험 요소

- **격자 다시 만들기 비용:** 구역 장애물은 영구 장애물이라 격자 키가 바뀐다. 레벨을 불러올 때 한 번만 만드므로 문제없다. 구역을 런타임에 켜고 끄는 기능은 이번 범위에 넣지 않는다.
- **`OnPath` 놓침:** 경로가 비어 있거나 문짝이 길 위로 열리면 반응하지 못할 수 있다. 경로가 비어 있고 이동이 막힌 경우에는 기존 185cm 규칙으로 대신 처리한다.
- **플레이어 높이:** `passHeight 250`은 플레이어가 서 있을 때(120cm) 기준이다. 사다리·점프 중 높이가 250을 넘는 경우가 없는지 확인해야 한다.
