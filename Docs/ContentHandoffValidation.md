# 콘텐츠 인수인계 실행 검증 기록

검증일: 2026-12-08 (한국 시간). 현재 미커밋 변경을 포함한 작업 폴더를 대상으로 실행했다. **Debug/Release x64 빌드 성공. 자동 검사 12개 중 10개 통과, 2개 실패**다. 따라서 문서만 보고 모든 경로를 문제없이 사용할 수 있다고 판정하지 않는다. 기본 콘텐츠 제작·프리팹·기존 맵 Play 경로는 확인했으며 아래 두 실패는 남아 있다.

## 빌드 검증

| 항목 | 실제 사용 환경·결과 |
| --- | --- |
| OS·도구 | Windows x64, Visual Studio 2022 Community 17.14.32, MSVC v143 |
| 솔루션 | 저장소 루트 `SeonEngine.slnx` |
| 구성 | Debug x64, Release x64 모두 종료 코드 0 |
| 최종 빌드 로그 | `Intermediate/HandoffValidation/Build_Debug_Final.log`, `Build_Release_Final.log` |
| 출력 | `Binaries/v143/x64/Debug/SeonEngine.exe`, `Binaries/v143/x64/Release/SeonEngine.exe` |

명령은 MSBuild의 절대 경로를 사용하고 `/nologo /m:2 /p:Configuration=Debug` 또는 `Release`, `/p:Platform=x64 /p:VisualStudioVersion=17.0 /verbosity:minimal`로 실행했다. 개발자는 VS 2022 Developer PowerShell에서 아래처럼 재현할 수 있다.

```powershell
msbuild ./SeonEngine.slnx /nologo /m:2 /p:Configuration=Debug /p:Platform=x64
msbuild ./SeonEngine.slnx /nologo /m:2 /p:Configuration=Release /p:Platform=x64
```

기존 설치·vcpkg 캐시를 사용한 빌드다. 새 PC의 최초 설치·의존성 다운로드, VS 2026/v145 실제 빌드, 성능 측정은 이번 검증에 포함하지 않았다. 최초 실행 시의 Windows SDK 접근 거절은 에이전트 샌드박스 제한이었고 승인된 권한으로 빌드를 완료했다. 프로젝트가 일반 사용자 환경에서 관리자 권한을 요구한다는 의미는 아니다.

## 실제 Play·편집 자동 검증

최종 Release 실행 파일로 아래 명령을 **순서대로** 실행했다. 실제 엔진 월드, EditorWorldSession, Jolt, 오디오 초기화와 필요한 검사에서 D3D12 렌더러·SceneCapture2D를 사용했다. OS 마우스/키보드를 조작한 테스트는 아니다.

| 실행 인자 | 종료 코드 | 확인 범위 |
| --- | --- | --- |
| `--level-scenario-rules-test` | 0 | 상태·직렬화·퍼즐·은신 등 규칙 |
| `--content-authoring-test` | 0 | 편집 필드·수치 우선순위, 실행 단계, 참조 복제, 독립 퍼즐, 아트 보존, 저장/재열기, Play/Stop, 스토리 ID 없는 별도 맵 |
| `--component-map-test` | 0 | Starter Set 기반 맵, Kit/Common 로드·저장·실제 동작, 두 문/열쇠 세트의 독립성, 네 방향 은신·방/셔터/패널·퍼즐·컨베이어·소리·카메라 |
| `--prototype-map-test` | 0 | 원본 맵의 사본 열기·저장·재열기, Play 복제, Pause/Resume/Stop·재실행, 메인 화면·CCTV 렌더 갱신 |
| `--trigger-authoring-test` | 0 | 선택·Inspector·영역·조건·동작·Undo/Redo·저장/재열기·실제 overlap 발동·Stop 복원 |
| `--hiding-authoring-test` | 0 | 은신 마커·방향·진단·Undo/Redo·저장/재열기·Play 판정·Stop 복원 |
| `--level-scenario-edit-test` | 0 | 편집 조명·저장·재열기·게임 초기화·Stop 후 조명 유지 |
| `--lv01-editor-play-test` | 0 | LV01 에디터 Play 입력, 독립 충돌·이동 메시 추종, 아트 교체, 이름 변경, Pause/Resume/Stop, 저장·재열기, 편집한 시작점·게임 화면 렌더 |
| `--overview-map-test` | 0 | Map_Overview 1280×720의 비어 있지 않은 화면, 배치 시작점, 교대 발 입력 시뮬레이션으로 실제 이동 |
| `--level-scenario-flow-test` | 0 | 1F에서 B1F 엔딩까지 0~126번, 총 127단계 연속 진행 |
| `--level-scenario-test` | 1 | 시작 카메라 거리 검사 실패. 아래 상세 참조 |
| `--walk-mode-test` | 1 | RenderMap 원본 JSON의 충돌 표식 때문에 맵 로드 실패. 아래 상세 참조 |

전체 결과는 `Intermediate/HandoffValidation/FinalResults.json`, 개별 로그는 `Final_<실행 인자에서 --를 뺀 이름>.log`다. 이 경로는 로컬 생성 결과이며 Git에 포함되는 문서·콘텐츠 원본이 아니다. 재실행하면 로그는 갱신된다.

재현 예:

```powershell
New-Item -ItemType Directory -Path ./Intermediate/HandoffValidation -Force | Out-Null
$engineExe = './Binaries/v143/x64/Release/SeonEngine.exe'
& $engineExe --component-map-test *> ./Intermediate/HandoffValidation/Final_component-map-test.log
$testExitCode = $LASTEXITCODE
Get-Content ./Intermediate/HandoffValidation/Final_component-map-test.log -Tail 30
"Exit code: $testExitCode"
```

## 실패 1: Map_Prototype 시작 카메라

`--level-scenario-test`는 실제 시작 이벤트를 실행해 `player.start` 인트로 카메라가 활성화된 것과 렌더 출력을 확인한 뒤, 카메라가 플레이어 기준점에서 100cm 넘게 떨어져 있어야 한다는 검사에서 실패한다.

- 측정: 카메라 월드 좌표 `(-1530.8, 102.2, -544.6)`, 플레이어 `(-1507.3, 0.0, -544.6)`.
- 플레이어 + `(0,160,0)`과 카메라 사이 거리: **62.4cm**, 검사 기준은 `> 100cm`.
- 로그: `Intermediate/HandoffValidation/Final_level-scenario-test.log`.
- 관련 위치: `Game/Source/BabyDoll/LevelScenarioTests.cpp`, `LevelScenarioRuntime.cpp`의 `PresentScenarioCamera`, Map_Prototype의 `player.start`와 주변 충돌.

시작 연출의 시야 품질은 합격으로 처리하지 않았다. 실제 플레이어·벽 간 충돌과 시작 카메라 구도를 별도로 점검해야 한다. 인트로 건너뛰기는 `--content-authoring-test`에서 상태·후속 단계 보존을 확인했고, 1F/B1F 엔딩 연속 진행도 통과했다. 따라서 이 실패를 게임 전체가 시작되지 않는 오류와 동일하게 해석하지 않는다. 이번 작업에서는 카메라 안전 기준을 낮추거나 게임 맵·런타임을 변경하지 않았다.

## 실패 2: RenderMap.json의 미해결 충돌 표식

`Game/Content/Maps/RenderMap.json`에는 아래 Git 충돌 표식이 남아 있다.

- 4행: `<<<<<<< HEAD`
- 5행: `=======`
- 77행: `>>>>>>> 1b63008d385f7a2d57c16d5aeb2d86321cf9f013`

`--walk-mode-test`는 이 파일을 `Intermediate/WalkMode/Maps/RenderMap_WalkTest.json`으로 복사해 Player Start·충돌을 추가하므로, 그대로 **byte 77에서 JSON 파싱 오류**가 난다. 이는 원본에 이미 있던 문제이며 테스트가 원본을 훼손한 결과가 아니다. 원본 RenderMap은 수정하지 않았다. 양쪽 아트·배치 중 무엇을 남길지 결정해 충돌을 해결한 뒤 이 검사를 다시 실행해야 한다.

현재 온보딩에서 RenderMap을 첫 작업 맵으로 사용하지 않는다. 기본 콘텐츠는 Map_Overview 또는 새 Starter Set 맵, LV01 에디터 Play는 LV01_Exhibition으로 확인한다. LV01 통과가 Player Start-only Walk Play 검사의 통과를 대신하는 것은 아니다.

## 검증 과정에서 보완한 테스트

테스트를 통과시키기 위해 콘텐츠 동작이나 실패 기준을 낮추지 않았다. 현재 런타임을 반영하지 못한 가정과 검사 순서를 다음처럼 수정했다.

- `ContentAuthoringTests.cpp`: 편집 맵에 구형 `Voxel teddy visual`이 반드시 있다는 가정을 제거했다. 실제 Play 플레이어 기준 자세와, 배치 리그가 있으면 그 저장 자세까지 수직인지 확인한다.
- `ContentKitTests.cpp/.h`: 설정된 커스텀 플레이어 모델·손 앵커 생성만 허용한다. 나머지 예상치 못한 Play 객체 생성은 계속 실패시킨다. 선택 검사 전에 렌더 카메라를 갱신해 네 방향 은신이 실제 시야를 사용하게 했다. 근접 숨김은 현재 지원 범위인 복셀/애니메이션 캐릭터를 구분하고 진단 출력의 printf 형식도 수정했다.
- `LevelScenarioTests.cpp`: 초기화가 큐에 넣은 시작 이벤트를 실행한 뒤 인트로 카메라를 검사한다. 월드 좌표와 거리를 기록하고 기존 `> 100cm` 기준은 유지한다. 이 검사는 여전히 실패하며 숨기지 않았다.

## 문서 보완과 미검증 범위

문서의 시작 버튼·솔로 버튼을 실제 한국어 캡션으로 바꾸고, Esc 메뉴와 에디터 Pause의 차이, 새 맵 생성 메뉴·Maps 폴더 조건, 독립 Starter Set과 스토리 맵의 차이를 추가했다. 캡션 원본 경로를 `Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.json`으로 바로잡고 Python/Pillow·생성 PNG/헤더 관계를 설명했다. 현재 Doll 외형이 Play에서 생성·연결될 수 있다는 점과 위 실패 두 개도 시작 문서에 연결했다.

사용자가 Computer Use를 허용하지 않아 **에디터 메뉴 클릭, 프리팹 드래그, Inspector 손조작, F7/F8 키 입력의 사람 기준 사용성은 검증하지 않았다.** 문서의 메뉴 경로·라벨·드롭 위치는 구현과 대조했으며, 같은 편집/저장/Play API와 네이티브 렌더는 자동 검사로 확인했다. 두 PC LAN·방화벽·네트워크 환경, 실제 스피커 청취 품질, 모든 아트의 육안 검수, 한글 캡션 생성 도구 재실행도 포함하지 않았다. 이 PC의 일반 PowerShell에는 `python` 명령이 없어 Python/Pillow가 필요한 도구는 별도 환경 준비가 필요하다.

시작 시 Maps·Prefabs·Config **129개 파일의 SHA-256을 기록하고 종료 시 원본 보존을 대조**했다. 원본 맵·프리팹·설정은 바꾸지 않았고, 테스트 산출물은 Intermediate 아래에 생성했다. 작업 전부터 있던 다른 미커밋 코드·콘텐츠 변경은 유지했다.
