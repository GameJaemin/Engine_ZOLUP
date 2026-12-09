# UIUX v5 작업 결과

후속 요청을 포함한 현재 상태는 [BabyDoll v5 현재 작업 목록](BabyDollV5작업목록.md)을 따른다. 아래는 최초 UIUX 작업의 결과/검증 이력이며, 이후 추가된 에디터 Play 타이틀·물리 키 입력·해상도·키 재설정·통로 선택·루트 이동 보완은 현재 작업 목록에서 확인한다.

기준: `CodexPrompt_UIUX_v5.md`, 2026-12-08 20:08 업데이트 기획서. 2026-12-09 추가 요청에 따라 **C 항목 전체는 이번 작업에서 제외**한다. 엔진과 `RenderMap.json`은 수정하지 않았다.

## UI 이전

| 요소 | 상태 |
|---|---|
| 박스 상호작용·대상 유지·잠김 피드백·F7 표시 | 완료 |
| 타이틀·계속하기·시작 카메라 이동·키보드 메뉴 | 완료 |
| 설정·음량·마우스 감도·저장 | 완료. 도움 기능 B/C의 효과 연결은 제외한 C 범위 |
| 상호작용 안내·심박·인벤토리·다음 발·자막·실수 표시·은신 방향 | 엔진 위젯으로 이전 |
| 지도·발전기·배선·보안 패널·안내문 | 엔진 위젯으로 이전. 발전기 신규 기획은 추가하지 않고 기존 기능 유지 |
| 후방 CCTV | 테두리·문구는 위젯, 영상은 기존 렌더 타깃 이미지 표시 유지 |
| 개발자·진단·LAN·F7·에디터 | 기존 ImGui 유지 |
| 옛 플레이어 ImGui·문구 아틀라스·생성기 | 정리 완료 |

## 게임플레이 A

| 항목 | 상태와 결과 |
|---|---|
| A1 층별 스티치·셔터 | 이번에 구현. 기존 Stitch 프리팹을 1F와 B1에 각각 배치. 활성 개체의 AI·모델·효과 참조를 전환하고 1F 개체는 비활성화. 귀환 셔터는 닫힌 채 체크포인트 복원 |
| A2 걸어 내려가는 계단 | 맵 작업 필요. 현재 맵에는 1F와 B1을 잇는 계단 지면 경로가 없어 기존 챕터 텔레포트 유지. 개체 전환·셔터는 적용 |
| A3 순찰 제한 | 이번에 구현. 자기 층에서 연결 가능한 지점만 선택. 아직 열지 않은 카드키 문·출입 금지 문·닫힌 스토리 셔터는 장벽으로 취급. 문·잔해의 충돌 상태가 바뀌면 다시 평가. 지점 목록이 그대로면 순찰 진행 유지 |
| A4 라디오 | 이번에 독립 지속 시간 적용. 기존 파괴·작동 중 줍기 제한·종료 후 재사용 규칙 유지 |
| A5 유인 인형 | 기존 이동·벽 충돌 유지. 막혀도 아트 하위 객체가 걷는 듯 움직이는 임시 표시 추가. 파괴 뒤 의심 도착 행동과 수치 데이터 연결 보완 |
| A6 내려놓기·숨기 | 발 앞에 놓도록 수정. 테이블 앞 비활성 내려놓기 후 숨기는 기존 우선순위 유지 |
| A7 통로 운반 | 기존 배치 손 앵커를 머리 본에 맞춰 아이템을 머리 위에 운반. 새 액터 생성 없음 |
| A8 라디오 방향 | 들고 있는 라디오의 앞면(+Z)이 카메라를 향하도록 정렬 |
| A9 고정 카메라 | 통로별 위치·바라볼 지점·화각 데이터 추가. 마우스 회전 무시와 0.5초 전환. 데이터가 없는 기존 통로는 기존 방식 유지 |
| A10 촉수 | 거리와 열기·닫기 속도를 GameRules로 이동 |
| A11 잔해 | 부서진 테이블을 낮추고 기울여 유지. 이동 충돌과 은신 표시 해제 |
| A12 스티치 클립 | 기존 상태별 Walk/Run 연결 유지. 클립·역할 변경 때만 교차 재생. 현재 자산에 Patrol_Walk가 없어 Scissorman_Walk 유지 |
| A13 플레이어 클립 | 기존 Crawl_Enter→Loop→Exit 연결 유지. 실제 Pickup 클립과 1.2초 행동·동일 입력 잠금 추가 |
| A14 아트 대기 역할 | Carry·PutDown·Caught·문 운반 역할 추가. 실제 모델에 클립이 없으면 기존 동작으로 대체. 새 클립 제작 없음 |
| A15 유인 조명 | Lure 프리팹에 SpotLight를 미리 배치. 오리는 들고 있을 때 아래, 움직일 때 앞·아래. 라디오도 소유·작동 상태에 맞춰 표시 |
| A16 가짜 추격 소리 | 반경 99999 강제 소리를 잠긴 스크립트 연출 중에만 유지. 일반 플레이에서는 소리가 끊긴 뒤 기존 추격 종료 규칙 적용 |

V4 전체 실행 경로는 사용하지 않았다. V4 경로는 액터 조립·도움 기능·입력 규칙까지 함께 바꾸므로, 기존 시나리오 경로에서 공용 `StitchBrainComponent`와 층별 `LayerNavigation::AgentFloor`를 재사용한다. 새 조립·필터 구현은 `ScenarioStitchActors.cpp`에 두었다.

## 지하 갇힘 수정

기존 `monster.2`는 동력제어실 내부 `(1280,-1280,300)`이었다. 배치된 지하 개체와 시작 마커를 메인 홀 `(650,-1280,-320)`로 옮겼다. 전용 실제 맵 검사에서 플레이어가 위층에 있는 동안 지하 스티치가 30초에 4331cm를 이동했다(시뮬레이션 30초). 층 전환 시 액터 수 증가가 없고, 1F 개체 정지·셔터 충돌·복원·새 게임 전환도 검사한다.

## B 수치

- 카메라 거리 430/560, 화각 80/96, 오른쪽 35, 위쪽 10, 지연 속도 16·최대 60. GameRules와 우선 적용되는 Player 프리팹에 함께 적용.
- 프롬프트의 ‘머리 위 75cm’를 따라 플레이어 높이 120+75=195cm를 기준점 높이로 저장했다. 최신 기획서 8장 표에는 ‘캐릭터 중심 위 75cm’라는 다른 표현이 있어, 이번에는 요청 프롬프트의 표현을 적용했다. `aimHeight`로 조정 가능하다.
- PlayerMaxSpeed 680, HideExitTime 1.0은 실제 맵에 이미 적용되어 있으며 다시 확인했다.
- **플레이어 반지름도 28 유지.** 30은 시나리오 단위 검사를 통과했지만, 일반 입력 자동 보행에서 지하 상층 복도의 `(312.7,-640,-1110)` 모서리에 걸렸다. 목표는 화물 리더기 접근점 `(-330,-640,-1110)`이었다. 실패 로그는 `Intermediate/UIUX-B-player30-normal-flow.log`. 실제 이동 검증의 결과를 따라 원래 값으로 되돌렸다.
- **스티치 반지름은 28 유지.** 60을 시험했을 때 기존 28로 통과하던 다음 순찰 구간의 경로가 끊겼다. 프롬프트의 예외 지시에 따라 되돌렸다. 30/60 적용에는 맵 여유 폭·순찰 지점 재배치 작업이 필요하다.

| 경로 / 출발 인덱스 | 출발 → 도착 (cm) |
|---|---|
| 1f.exhibit / 0 | (202,0,608) → (-412,0,405) |
| 1f.loop / 0 | (-446,0,-162) → (742,0,-270) |
| 1f.loop / 1 | (742,0,-270) → (202,0,608) |
| 1f.loop / 2 | (202,0,608) → (-446,0,-162) |

60cm 시험 로그: `Intermediate/UIUX-B-floor-60.log`. 일반 문은 통과 가능하게 두고, 원래 통과 가능했던 순찰 구간을 두 반지름으로 비교했다. 실제 카메라 팔은 벽·천장 충돌에 따라 설정 거리보다 짧아질 수 있다.

## 새 데이터와 저작 방법

| 데이터 | 기본값 / 용도 |
|---|---|
| ContentItem.interactionBoxCenter / interactionBoxHalf | (0,0,0). half 전체 0이면 가장자리+150cm 자동 박스, 세 축 양수면 직접 저작. 기존 crawlZone 필드도 읽음 |
| passageFixedCamera | false. 켜면 해당 통로의 고정 카메라 사용 |
| passageFixedPosition / passageFixedTarget / passageFixedFov | 로컬 (0,150,-300) / (0,60,0) / 65°. 위치·시선은 통로 배치 좌표로 변환 |
| fixedCamBlendTime / pickupSeconds | 0.5초 / 1.2초 |
| radioDuration / radioCrackleSeconds | 10초 / 3.2초. 라디오 총 13.2초 |
| lureDuration / lureRadius / lureSpeed | 10초 / 4500cm / 50cm/초 |
| tentacleOpenStartDistance / tentacleOpenFullDistance | 1500 / 650cm |
| tentacleOpenSpeed / tentacleCloseSpeed | 0.9 / 0.55 |
| titleCameraBlendSeconds / titleCameraEasePower | 1.8초 / 2 |
| GameRig 역할 titleCamera | 배치 마커의 위치·방향을 타이틀 카메라로 사용. 없으면 기존 정면 구도 |
| GameRig 역할 stitch / stitchBasement | 각 층에 하나씩 미리 배치. 현재 B1 시작 위치는 지하 프리팹의 위치가 기준 |
| headAnchor | 캐릭터 데이터의 머리 본 이름. 기본 head |
| 캐릭터 클립 역할 | pickup, carryIdle, carryWalk, carryRun, putDown, caught, interactCarry. 실제 glTF에 같은 이름의 클립이 들어오면 사용 |
| ThirdPersonCamera aimHeight / verticalOffset / maxLag | 195 / 10 / 60cm. 거리·화각과 함께 Player 프리팹에서 편집 |
| LureLight | 프리팹에 배치된 SpotLight. 임시 흰색·밝기 0.5·범위 300cm·콘 30°. 색·밝기 등은 해당 라이트 Inspector에서 편집 |

상호작용 박스는 F7에서 확인한다. 통로 카메라는 `passageFixedCamera`를 켜고 두 로컬 지점과 화각을 정한다. 콘텐츠 객체·라이트·아트는 에디터 프리팹에 미리 배치한다. 동작 코드는 작은 cpp로 작성하고 헤더에는 선언만 둔다. 새 파일은 vcxproj와 filters에 함께 등록한다. 자세한 공통 규칙은 `Game/AGENTS.md`를 따른다.

## 외부 에셋

| 에셋 | 라이선스 | 출처 |
|---|---|---|
| Kenney UI Pack 패널·슬라이더 | CC0 | https://kenney.nl/assets/ui-pack |
| Kenney Input Prompts 키·마우스 | CC0 | https://kenney.nl/assets/input-prompts |
| Creepster 제목 폰트 | SIL OFL 1.1 | https://github.com/google/fonts/tree/main/ofl/creepster |
| Noto Sans CJK KR 본문 폰트 | SIL OFL 1.1 | https://github.com/notofonts/noto-cjk |

실사용 파일만 `Game/Content/BabyDoll/UI/ThirdParty`와 `Fonts`에 두었다. 각 폴더의 LICENSE·SOURCE.md에 원문 라이선스와 출처를 보관한다. 경로·색·글자 크기는 HudStyle에서 관리하므로 같은 경로 파일 교체로 아트를 바꿀 수 있다.

## 엔진 제약과 남긴 작업

- World UI가 기존 SceneCapture 결과에 자동 합성되지 않아 Game 뷰포트에서 기존 렌더 참조와 유지형 위젯을 함께 표시한다. 플레이 콘텐츠 액터를 생성하지 않는다.
- ImageWidget은 렌더 타깃을 직접 표시하지 못하므로 CCTV 영상만 기존 ImGui 이미지 방식을 유지한다.
- 물리 body 한도 64 때문에 가까운 상호작용 센서만 등록하고 여유 8개를 남긴다. 전체 박스의 기하 포함 상태도 동기화해 활성 대상 누락을 막는다.
- 맵 리비전이 달라지면 이전 저장 불러오기가 거절될 수 있다. 이 경우 계속하기 실패 문구를 확인하고 새 게임으로 테스트한다.
- 실제 계단 경로, 30/60cm 반지름의 이동 여유 폭, 최종 타이틀 카메라 배치는 맵에서 확인·저작해야 한다.
- Carry·Caught·Interact_Door_Carry, 잔해 모델·낡은 텍스처, 전용 문 두드리기·파괴 클립, 병아리 모자·보호막 외형은 아트 대기.
- 키 리바인드·월드 퍼즐·스토리 단서·아이템 수량·미정 소리 반경·머리 돌리기·아이템 운반 AI·보류된 발전기는 새로 구현하지 않았다.
- C의 챕터 종료 조건·셔터 저장 토글/연출·B1 활성 시점 옵션·도움 B/C 효과 등은 사용자 요청으로 제외했다. 기존 동작은 유지한다.

## 검증

Debug x64(v143 14.44.35207) 빌드와 규칙·층별 전환·콘텐츠·컴포넌트 맵·은신·트리거·창 입력·가이드·UI 캡처 검사를 실행했다. 최종 전체 시나리오와 핵심 회귀 검사는 통과했다. 추가 무사망 자동 플레이는 아래의 검증 한계가 남았다.

| 검사 | 결과 | 로그 |
|---|---|---|
| Debug x64 빌드 | 통과 | Intermediate/UIUX-active-actors-build.log |
| 규칙 | 통과 | Intermediate/UIUX-final-level-scenario-rules-test.log |
| 층별 전환·실제 순찰·장애물 재평가·비활성화 | 통과 | Intermediate/UIUX-completion-level-scenario-floor-test.log |
| 콘텐츠 저작·장치·캐릭터·촉수 | 통과 | Intermediate/UIUX-completion-content-authoring-test.log |
| 컴포넌트 맵·은신·트리거 저작 | 통과 | Intermediate/UIUX-final-*-test.log |
| 게임 창 입력 | 통과 | Intermediate/UIUX-completion-babydoll-window-test.log |
| 가이드·메뉴·마킹 | 통과 | Intermediate/UIUX-final-level-scenario-guide-test.log |
| 실제 GPU UI 캡처·경계·무스폰 | 통과, 36장 | Intermediate/UIUX-completion-uiux-v5-test.log |
| 전체 시나리오·복원·유인·LAN 스냅샷 | 통과 | Intermediate/UIUX-completion-level-scenario-test.log |
| 추가 무사망 자동 플레이 | B1 동력실 접근 중 포획으로 중단 | Intermediate/UIUX-completion-level-scenario-flow-test.log |

주요 커밋: 7ef3ec3(운반·통로 카메라), fa13f9e(층별 스티치·셔터·순찰), 70117d5(B 수치), b33780f(실제 비활성화·순찰 진행·타이틀 포즈·회귀 보완).

추가 무사망 자동 플레이는 1F 튜토리얼·직원실 유인/감금·B1 진입·벨트 하강·실제 인형 내려놓기·전력 복구·카드 획득까지 통과했다. B1 동력실 접근 중 플레이어 (129.6,-1280,-405.6), 스티치 (217.1,-1280,-493.8)에서 포획되어 테스트가 중단됐다. 무사망 엔딩 완주는 확인하지 못했으며, 새 지하 순찰에 맞는 회피 전략과 실제 플레이 확인이 필요하다. 이 추가 검사의 실패를 전체 통과로 집계하지 않았다.

가이드 검사의 수동 챕터 전환에는 표시 상태와 카메라 보간 기준점을 함께 맞췄다. 캡처는 은신 포즈가 안정된 뒤 저장하며, 게임이 멈춘 타이틀에서도 인형 포즈의 재생 시간이 진행되는지 검사한다. 자동 플레이는 새 상호작용 박스 밖에 활성 유인 인형을 놓고, 스티치의 현재 속도와 은신 탈출 시간을 고려해 나온다.

캡처 경로: `Intermediate/UIUXV5/`. 타이틀·이동 중간·평상시·회색/흰색 안내·은신·라디오·Esc·설정·지도·리스폰·클리어 12상태를 1920×1080, 1280×720, 2560×1440에서 저장한다.

직접 플레이에서는 1F→B1 전환의 닫힌 셔터와 비활성 1F 스티치, B1 홀의 순찰과 방 출입, 문턱·테이블·지하 상층 모서리의 플레이어 이동, 새 카메라 구도를 우선 확인한다. 자동 검사는 실제 사람의 키 입력·창 포커스·공포 연출 판단을 대신하지 않는다.

## 변경 파일 목록

41e14f0 이후 이번 UIUX 작업 전체의 파일 목록이다. A=추가, M=수정, D=삭제, R=이동/이름 변경. 입력 프롬프트 원본은 커밋하지 않았다.

```text
M	Game/Content/BabyDoll/Config/Characters.json
M	Game/Content/BabyDoll/Config/Prototype.json
A	Game/Content/BabyDoll/Fonts/LICENSE
A	Game/Content/BabyDoll/Fonts/NotoSansCJKkr-Regular.otf
A	Game/Content/BabyDoll/Fonts/SOURCE.md
D	Game/Content/BabyDoll/LevelDesign/Presentation/HudLabels.png
D	Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.json
D	Game/Content/BabyDoll/LevelDesign/Presentation/PlayGuide.png
M	Game/Content/BabyDoll/LevelDesign/Rules.json
A	Game/Content/BabyDoll/UI/ThirdParty/Creepster/Creepster-Regular.ttf
A	Game/Content/BabyDoll/UI/ThirdParty/Creepster/LICENSE
A	Game/Content/BabyDoll/UI/ThirdParty/Creepster/SOURCE.md
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/LICENSE
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/SOURCE.md
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_d.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_enter.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_escape.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_period.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_s.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_t.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/keyboard_w.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/mouse_move.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyInput/mouse_right.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/LICENSE
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/SOURCE.md
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_00.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_01.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_02.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_10.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_11.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_12.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_20.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_21.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/panel_22.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/slider_handle.png
A	Game/Content/BabyDoll/UI/ThirdParty/KenneyUI/slider_track.png
A	Game/Content/BabyDoll/UI/error_left.png
A	Game/Content/BabyDoll/UI/error_right.png
A	Game/Content/BabyDoll/UI/title_shade.png
M	Game/Content/Maps/Map_Prototype.level.json
M	Game/Content/Prefabs/Characters/Player.prefab.json
M	Game/Content/Prefabs/Kit/Lure.prefab.json
M	Game/Source/BabyDoll/BabyDollApplication.cpp
M	Game/Source/BabyDoll/BabyDollApplication.h
M	Game/Source/BabyDoll/BabyDollAudioSystem.cpp
M	Game/Source/BabyDoll/BabyDollAudioSystem.h
M	Game/Source/BabyDoll/BabyDollHud.cpp
M	Game/Source/BabyDoll/BabyDollV4.cpp
A	Game/Source/BabyDoll/BabyDollWidgetHud.cpp
A	Game/Source/BabyDoll/BabyDollWidgetMenus.cpp
A	Game/Source/BabyDoll/BabyDollWidgetModals.cpp
M	Game/Source/BabyDoll/ChapterContent.cpp
M	Game/Source/BabyDoll/ChapterSave.cpp
M	Game/Source/BabyDoll/CharacterContent.h
M	Game/Source/BabyDoll/ContentAuthoring.cpp
M	Game/Source/BabyDoll/ContentAuthoringTests.cpp
M	Game/Source/BabyDoll/ContentAuthoringTests.h
M	Game/Source/BabyDoll/ContentFieldViews.cpp
M	Game/Source/BabyDoll/ContentScene.cpp
M	Game/Source/BabyDoll/ContentScene.h
M	Game/Source/BabyDoll/ContentSceneRuntime.cpp
M	Game/Source/BabyDoll/ContentSceneState.h
A	Game/Source/BabyDoll/HudRoot.cpp
A	Game/Source/BabyDoll/HudRoot.h
A	Game/Source/BabyDoll/HudStyle.cpp
A	Game/Source/BabyDoll/HudStyle.h
M	Game/Source/BabyDoll/InteractionAssist.h
A	Game/Source/BabyDoll/InteractionOverlaps.cpp
A	Game/Source/BabyDoll/InteractionOverlaps.h
M	Game/Source/BabyDoll/InteractionPromptUi.cpp
M	Game/Source/BabyDoll/InteractionPromptUi.h
A	Game/Source/BabyDoll/InteractionSelectionTests.cpp
A	Game/Source/BabyDoll/InteractionVolumeTests.cpp
A	Game/Source/BabyDoll/InteractionVolumeTests.h
A	Game/Source/BabyDoll/InteractionVolumeVisualizer.cpp
A	Game/Source/BabyDoll/InteractionVolumeVisualizer.h
A	Game/Source/BabyDoll/InteractionVolumes.cpp
A	Game/Source/BabyDoll/InteractionVolumes.h
M	Game/Source/BabyDoll/LevelEditorApplication.h
A	Game/Source/BabyDoll/LevelScenarioFloorTests.cpp
M	Game/Source/BabyDoll/LevelScenarioFlowTests.cpp
M	Game/Source/BabyDoll/LevelScenarioGuide.cpp
M	Game/Source/BabyDoll/LevelScenarioGuide.h
M	Game/Source/BabyDoll/LevelScenarioGuideTests.cpp
M	Game/Source/BabyDoll/LevelScenarioGuideTests.h
M	Game/Source/BabyDoll/LevelScenarioOnline.h
M	Game/Source/BabyDoll/LevelScenarioPresentation.cpp
M	Game/Source/BabyDoll/LevelScenarioPresentation.h
M	Game/Source/BabyDoll/LevelScenarioRuntime.cpp
M	Game/Source/BabyDoll/LevelScenarioTests.cpp
M	Game/Source/BabyDoll/LevelScenarioTests.h
M	Game/Source/BabyDoll/LevelScenarioUi.cpp
M	Game/Source/BabyDoll/OrbitCameraComponent.cpp
M	Game/Source/BabyDoll/OrbitCameraComponent.h
A	Game/Source/BabyDoll/PlayerGameHud.cpp
A	Game/Source/BabyDoll/PlayerGameHud.h
A	Game/Source/BabyDoll/PlayerModalHud.cpp
A	Game/Source/BabyDoll/PlayerModalHud.h
A	Game/Source/BabyDoll/PlayerUi.cpp
A	Game/Source/BabyDoll/PlayerUi.h
M	Game/Source/BabyDoll/PrototypeMapComponent.cpp
M	Game/Source/BabyDoll/PrototypeMapRegistration.cpp
A	Game/Source/BabyDoll/PrototypeMapViewport.cpp
M	Game/Source/BabyDoll/PrototypeMapViewport.h
M	Game/Source/BabyDoll/PrototypeTypes.cpp
M	Game/Source/BabyDoll/PrototypeTypes.h
M	Game/Source/BabyDoll/README.md
R065	Game/Source/BabyDoll/PlayGuideLabels.h	Game/Source/BabyDoll/ScenarioGuideKeys.h
M	Game/Source/BabyDoll/ScenarioOverlapTriggers.h
A	Game/Source/BabyDoll/ScenarioStitchActors.cpp
A	Game/Source/BabyDoll/ScenarioStitchActors.h
M	Game/Source/BabyDoll/StitchBrainComponent.h
M	Game/Source/BabyDoll/StitchVisualComponent.cpp
M	Game/Source/BabyDoll/StitchVisualComponent.h
A	Game/Source/BabyDoll/StitchVisualTests.cpp
A	Game/Source/BabyDoll/StitchVisualTests.h
M	Game/Source/BabyDoll/ThirdPersonCameraAuthoring.h
M	Game/Source/BabyDoll/Tools/ApplyLevelPresentation.py
D	Game/Source/BabyDoll/Tools/BuildPlayGuide.py
D	Game/Source/BabyDoll/Tools/RenderPlayGuideCapture.py
M	Game/Source/BabyDoll/TraversalComponent.cpp
M	Game/Source/BabyDoll/TraversalComponent.h
M	Game/Source/BabyDoll/TriggerAuthoring.cpp
A	Game/Source/BabyDoll/V5ItemTests.cpp
A	Game/Source/BabyDoll/V5ItemTests.h
A	Game/Source/BabyDoll/WidgetCaptureTests.cpp
A	Game/Source/BabyDoll/WidgetCaptureTests.h
A	Game/Source/BabyDoll/WidgetMenuTests.cpp
M	Game/Source/GameLaunch.h
M	Game/Source/GameLaunchReviewTests.cpp
M	Game/Source/GameLaunchScenarioTests.cpp
M	Game/Source/GameMain.cpp
M	SeonEngine.vcxproj
M	SeonEngine.vcxproj.filters
A	Docs/UIUXV5결과.md
```
