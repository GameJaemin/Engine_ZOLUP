# Map_Prototype 수정 후 비교 검증

> 과거 검증 이력: 2026-12-06에 구형 `--contents` 장면·Gallery·전용 에디터를 제거했다. 현재 실행과 검증은 [Map_Prototype](MapPrototype.md)을 따른다.
이 문서는 2026-12-04의 v3 이전 비교 기록이다. 현재 v4 변경과 검증은 [BabyDollV4Prototype.md](BabyDollV4Prototype.md)를 참조한다.

2026-12-04, Release 실행 파일을 --editor와 --contents로 각각 실행했다. 최신 에디터에서 Content Browser > Maps > Map_Prototype을 직접 열고 기본 Play 버튼으로 실행했다. 직접 플레이 관찰과 자동 검사 결과를 구분한다.

## 발견했던 세 문제와 수정

| 문제 | 수정 | 확인 |
| --- | --- | --- |
| 기본 Viewport 탭이 숨겨지면 3D 영상·CCTV 정지 | 게임 측 PrototypeMapViewport가 1×1 보조 렌더 요청을 유지한다. 기본 Viewport가 표시되면 기존 요청을 우선 사용한다. | 기본 Viewport를 열지 않은 Play 탭에서 발 입력과 위치 이동 후 화면 갱신, 실제 CCTV 영상 확인. 숨겨진 EditorViewport 조건의 프레임 변화·CCTV readback 검사 통과 |
| 황동 열쇠 높이 105cm | 원래 Gallery 배치인 100cm로 복구. 변환기도 실행 중 흔들림 대신 원본 배치 Transform을 저장하도록 수정 | 저장 Transform Y=100, 실행 판정 Y=0 검사 및 열쇠 획득·문 해제 검사 통과 |
| 작은 Play 영역에서 HUD·메뉴 겹침 | Game / Controls·Settings 화면 분리, 메뉴 스크롤, 작은 화면용 간소화 HUD·CCTV, 이미지 내부 클리핑, 안내도 크기 제한 | 작은 도킹 영역과 큰 화면에서 메뉴·HUD·CCTV 확인. 공간이 320×180보다 작으면 확장 안내 표시 |

엔진·렌더러 소스는 변경하지 않았다. 최초 해결에서 추가했던 Editor WorldContext 접근자는 제거했다. 현재는 Game 측 빈 렌더 중계 칸이 공개 캡처 등록 API로 실제 Play World의 캡처 요청을 전달하며, 공용 에디터 소스 변경은 없다. 기존 --contents 진입 경로, Gallery 씬과 공용 설정은 유지했다. 콘텐츠 프로그래머용 구형 에디터는 네이티브 실행 경로에 생성하지 않는다.

## 직접 플레이 비교

| 항목 | 결과 |
| --- | --- |
| 맵 열기·Play·입력 | 최신 에디터에서 직접 실행. S / Period 입력에 공간 영상·심박·다음 발 표시가 함께 갱신됨 |
| 작은 영역 메뉴 | Controls·Settings가 스크롤 영역에 머무름. Esc로 조작 해제 후 Continue로 복귀 |
| CCTV | 두 모드에서 실제 몬스터 영상 확인. 새 모드의 작은 화면에서도 영상과 거리 표시 갱신 |
| 사다리 | 두 모드의 Ladder bottom에서 사다리 표시, T 입력으로 CLIMBING 진입. 새 모드 발 입력 반응 확인 |
| 기어가기 | 두 모드에서 통로 진입, 낮은 고정 카메라와 웅크린 캐릭터 및 HIDDEN 상태 확인. 비교 시 AI를 꺼 추격 타이밍 차이를 제거 |
| 매달리기 | 두 모드에서 Hold to hang 안내와 T 탭 후 해제 확인. 지속 누르기·체력 소진은 자동 검사로 확인 |
| 상층·소등·잡힘 | 새 모드 상층에서 가까운 몬스터에 의한 소등, 잡힘 페이드, 상층 체크포인트 복귀와 조명 복구 확인. 기존 모드에서도 잡힘 후 복귀 확인 |
| 대피 안내도 | 새 모드 2F 안내도에서 T로 열기·일시정지·T로 닫기·게임 복귀 확인. 안내도는 Play 영역 내부에 표시 |
| 기존 장면 | 기존 메뉴·Edit scene 항목·장면 표시 유지 확인. 씬 저장이나 삭제는 하지 않음 |

사다리 전체 오르기, 기어가기 출구까지 이동, 테이블 숨기·나오기, 열쇠·문·탈출 전체 과정은 이번 직접 조작으로 완주하지 않았으며 아래 자동 검사로 확인했다.

## 자동 검증

최종 Release 빌드 성공. 다음 네 실행은 모두 종료 코드 0이다.

| 명령 | 검증 내용 |
| --- | --- |
| --prototype-map-test | 실제 EditorWorldSession으로 열기·저장·재열기·Play 복제, 위치·재질 편집 반영, 구형 에디터/숨은 게임 World 미생성, 숨기·안전한 나오기, 사다리·기어가기 출구 도달, 매달림 체력 소진·낙하, 유리·항아리·심벌즈 소리 이벤트와 항아리 파괴, 협동 발 이동, 체크포인트 복귀, 열쇠 획득·문 해제·탈출, Pause/Resume/Stop·재실행, 기본 Viewport가 숨겨진 상태의 지속 화면 갱신·CCTV 출력 |
| --babydoll-test | 기존 이동·솔로 입력 매핑·심박·청각·AI 추격/잡힘·계단·특수 이동·조명·물리 및 오디오 규칙 회귀 검사: 0 failures |
| --babydoll-scene-test | 기존 콘텐츠 씬 실행, 모델·배치·소리 사물·물리 등록·저장/복구·Gallery 복귀: 0 failures |
| --lv01-editor-play-test | 기존 최신 에디터 LV01의 Play·입력·충돌·Pause/Resume/Stop·저장·렌더 출력·원본 보존 회귀 검사 통과 |

로그: Intermediate/MapPrototype-fixes-{build,test,core,legacy,lv01}.log. 렌더 결과: Intermediate/BabyDoll/Tests/Map_Prototype_Play.rgba.

## 배치와 남은 확인 범위

이전 대조에서 Gallery 152개 배치의 누락은 없었고, 네이티브 맵의 추가 6개는 기존 런타임 기본 기능인 Evacuation map 1F/2F, Glass tile sample, Breakable pot sample, Cymbal toy sample, Lure sample이었다. 당시 유일한 배치 차이였던 황동 열쇠 높이를 이번에 수정했다. Intermediate/MapPrototype-placement-comparison.json은 수정 전 대조 기록이다.

확인한 범위에서는 추가 기능 누락이나 동작 불일치를 발견하지 않았다. 다만 원격 PC와의 LAN 협동, 실제 출력 음원의 청취, 모든 동작·연출의 프레임 단위 동등성은 검증하지 않았다. 물리·솔로 매핑 등은 공유 게임/씬 검사 범위이며 모든 항목을 네이티브 맵에서 직접 조작한 결과로 해석하면 안 된다. 유인물은 네이티브 배치 존재를 확인했지만 이번 직접 플레이·개별 동작 검증은 하지 않았다.

네이티브 맵은 에디터 테스트 상태로 시작하므로 Play 재시작 시 디스크 체크포인트를 자동으로 불러오지 않는다. 기존 --contents의 자동 불러오기와는 Play 격리 정책 차이가 있다. 저장 경로도 map-prototype-<fingerprint>.json으로 분리한다.

별도 --babydoll-gallery-export-test의 문 교체 모델 전제 실패 1개는 이전 검사에서 작업 전 실행 파일에도 재현됐다. 기존 Gallery에 해당 교체 모델이 지정되지 않은 상태이며 이번 수정 대상으로 변경하지 않았다.
