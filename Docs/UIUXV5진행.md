# UIUX v5 구현·검증 기록

기준: `CodexPrompt_UIUX_v5.md`, `D:/download_D/BabyDoll_기획서_v5_2008_업데이트_AI_전체텍스트.md`.

## 완료한 단계

- 1단계 `b024d74`: 대상 로컬 상호작용 박스, 종류별 자동 박스, 배치 루트 센서, 후보 유지, 잠김 피드백, 출구 하나 표시, Inspector/F7 표시.
- 2단계 `d624f02`: Kenney UI/Input(CC0), Creepster/Noto(OFL), Game 폰트, 유지형 위젯/9-slice/줄바꿈/타이핑/페이드 헬퍼.
- 3단계 `80cc3c5`: 키보드 타이틀·Esc·설정·클리어 메뉴, 설정 저장, 카메라 보간, 배치 `role=titleCamera` 마커 지원.

## 현재 검증

- Debug(v143 14.44.35207, x64) 빌드 성공.
- 1단계 콘텐츠·규칙·컴포넌트 맵·트리거·은신·기본 게임 테스트 성공.
- 2단계 콘텐츠 테스트 성공.
- 3단계 콘텐츠 및 메뉴 키 입력·UTF-8·줄바꿈 테스트 성공.
- 기존 시나리오 테스트의 시작 카메라 밀착 실패를 수정한 뒤, 더 뒤쪽의 문 테스트가 열린 상태를 상속하는 문제를 확인해 초기 상태를 명시했다. 전체 시나리오는 재검증 필요.

## 데이터와 엔진 제약

- `ContentItem.interactionBoxCenter/interactionBoxHalf`: 로컬 cm. half가 모두 0이면 물체 가장자리+150cm 자동 박스. 양수 3축이면 사용자 박스. 이전 `crawlZone*` 직렬화 유지.
- 엔진 Jolt 동시 body 제한은 64개다. Game에서 가까운 센서만 등록하고 8개 여유를 남긴다. 전체 대상의 정확한 OBB 포함 상태도 동기화해 등록 예산에 따른 활성 누락을 방지한다.
- `titleCameraBlendSeconds=1.8`, `titleCameraEasePower=2`: GameRules에 노출. 타이틀 마커가 없으면 플레이어 정면 구도.
- 설정 파일: `Game/Saved/BabyDoll/Settings.json`. 볼륨·감도·도움 기능 설정.
- SceneCapture에는 엔진 World 위젯이 자동 포함되지 않는다. Game 뷰포트가 기존 배치 컴포넌트의 렌더 참조를 합성하고 별도의 비갱신 UI World에 위젯을 붙이도록 연결 중이다. 콘텐츠 객체를 생성하지 않는다.
- ImageWidget은 렌더 타깃을 직접 받지 못한다. CCTV 영상만 ImGui 이미지 유지, 프레임/한국어 문구는 위젯으로 이전.
- `Engine/` 및 `RenderMap.json`은 수정하지 않는다.

## 진행 중 / 이후

- 4단계: 플레이어 HUD·전체 화면 지도·읽기/미니게임 위젯 이전 및 1920/1280/2560 캡처 검증.
- 이후: A1–A16의 기존 구현 대조와 누락 보완, B 수치 별도 커밋, C 토글 별도 커밋, 전체 회귀 테스트, 최종 보고.

완료 보고서는 전체 검증 후 갱신한다. 현재 문서는 전체 완료를 의미하지 않는다.

4단계 검증 완료: --uiux-v5-test(12상태 × 3해상도, 총36PNG, 배치 범위/객체 무스폰), --content-authoring-test, --component-map-test, --hiding-authoring-test, --level-scenario-rules-test, --level-scenario-test 모두 exit 0. 캡처: Intermediate/UIUXV5/. 수직 슬라이딩 문 검사는 수평 거리 대신 3D 거리로 수정했고, 프롬프트 검사는 새 박스/잠김 사유 기준으로 갱신했다.

UI 정리 검증 완료: Debug 빌드, --level-scenario-guide-test, --content-authoring-test, --uiux-v5-test, --babydoll-window-test 모두 exit 0. Game HUD가 플랫폼 뷰포트의 내부 포인터를 복사하던 종료 어설션을 위치·크기만 사용하는 방식으로 수정했다. HudLabels/PlayGuide 이미지와 생성기를 제거하고 논리적 가이드 키는 ScenarioGuideKeys.h에 유지했다. 플레이어 기본 토스트도 한국어로 바꿨다.

A10: OpenStartDist 1500 / OpenFullDist 650 / OpenSpeed 0.9 / CloseSpeed 0.55를 GameRules로 노출하고 실제 촉수 컴포넌트의 거리·증감 속도 테스트를 통과했다. A12: 기존 상태별 걷기/달리기는 유지하고 클립이 바뀔 때만 교차 재생한다. 현재 스티치 자산에는 Patrol_Walk가 없어 기존 Scissorman_Walk를 유지한다. Debug, 콘텐츠 및 규칙 검사 exit 0.

A4/A6/A11/A16: radioDuration=10초를 인형과 분리(라디오 총 3.2+10초), lureDuration/lureRadius GameRules, 발 앞(플레이어 반지름 이내) 내려놓기, 물체 이동을 따라가는 상호작용 박스, 유인 물체 파괴 직후 의심 도착의 듣기 상태, 테이블 잔해 유지·논리 충돌 해제, 가짜 추격 소리를 잠긴 연출 중에만 적용. 규칙·콘텐츠·전체 시나리오 검사 exit 0. A5의 벽 앞 걷는 임시 표시는 아이템 표현 보완에서 처리한다.
