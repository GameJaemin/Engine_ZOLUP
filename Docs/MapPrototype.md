# Map_Prototype

현재 맵은 **v4** 규칙이다. [v4 반영 내용·에디터 도움 설정·검증 범위](BabyDollV4Prototype.md)를 우선 확인한다. 아래 이전 목록은 최초 v3 이전 이력이며, 사다리·천장 봉은 현재 네이티브 맵에서 제거했다. 기존 `--contents`는 v3로 유지한다.

`--editor`로 최신 에디터를 열고 Content Browser의 `Game/Content/Maps/Map_Prototype.level.json`을 연다. 기본 툴바의 Play로 실행하며, `Map_Prototype Play` 창의 Game 화면을 클릭하면 조작한다. Controls / Settings에서 메뉴를 조작하고 Continue로 게임에 복귀한다. 작은 Play 영역에는 간소화 HUD를 표시하며, 320×180보다 좁으면 영역 확대를 안내한다. Esc로 마우스를 해제하고 기본 툴바의 Pause / Play / Stop을 사용한다.

## 이전 내용

- Gallery 저장 배치 152개와 현재 코드에서 병합되는 기본 기능 배치 6개를 네이티브 맵의 `PrototypePlacementComponent` 158개로 변환했다.
- 바닥·벽·전시물·문·열쇠·테이블·계단·사다리·통로·봉·조명·물리 상자와 캐릭터 미리보기를 일반 Transform / Mesh / Light 계층으로 저장한다. 기존 glTF 인스턴스의 내부 소유 정보는 가져오지 않는다.
- 사다리·계단·기어가기 통로·상층 바닥처럼 판정과 외형이 연결된 배치는 네이티브 부모·자식 관계로 묶는다.
- 협동/솔로 발 입력, 심박과 소리 판정, 스티치 AI·추격·잡힘, 숨기, 특수 이동, 열쇠·문·탈출, 체크포인트, 대피도와 소리 사물, CCTV, 근접 소등, 물리 상자, 게임 오디오와 LAN 게임 규칙은 기존 게임 실행 코드를 공유한다.
- 캐릭터·효과음·튜닝 에셋은 기존 공용 콘텐츠 설정을 사용한다. 맵 배치는 Gallery 씬 파일을 다시 읽지 않고 열린 네이티브 맵에서 얻는다.

## 편집

Hierarchy에서 배치 루트를 선택해 Transform으로 이동한다. 게임 기능은 루트의 `PrototypePlacementComponent`에서 설정한다. Kind / Behavior는 종류 선택, Enabled는 게임 사용 여부, Collision / Half Extents는 게임 판정, Range / Order / Respawn Offset은 해당 종류의 이동·순찰·부활 설정이다. 문·숨기·열쇠 등 기존 기능의 배치 유효성 조건은 Play 전에 검사한다.

메시와 재질은 배치의 자식에 있는 기본 `StaticMeshComponent`에서 편집할 수 있다. 맵과 재질 파일은 최신 에디터의 기본 저장·Undo/Redo·스냅샷 기능을 사용한다. 천장과 상층 슬래브는 해당 폴더 또는 연결된 Ground 계층에서 Hierarchy의 눈 버튼으로 숨겨 내부를 확인한다.

`Map_Prototype session`의 `PrototypeMapComponent`가 게임 실행과 기본 SceneCapture2D 출력을 담당한다. Solo Controls 기본값은 꺼짐이며, 게임 메뉴에서도 솔로/협동을 선택할 수 있다. 협동은 S / Period, 상호작용 T이고 솔로는 S / D, 상호작용 마우스 오른쪽 버튼이다.

Play에서는 에디터가 만든 복제 월드 안에서 게임 실행 객체를 준비한다. 배치 Transform, 게임 설정, 자식 메시·재질·광원 설정을 이 실행 객체에 적용한다. 게임이 변형하거나 삭제하는 객체는 Play 복제본에 한정된다. Stop 후 원래 편집 월드로 돌아간다. CCTV 등 실행 중 객체 생성은 엔진의 월드 순회가 끝난 뒤 수행한다.

기존 콘텐츠 프로그래머용 에디터, 전용 기즈모·에셋 브라우저·씬 저장 UI는 이 실행 경로에서 생성하지 않는다. 게임 HUD와 메뉴는 Play 화면 안에 배치한다. 네이티브 맵의 테스트 체크포인트는 `Binaries/BabyDollSave/map-prototype-<fingerprint>.json`으로 구분한다.

## 보존 범위

`--contents`, `--babydoll-editor`, 기존 Gallery 씬과 공용 설정은 보존한다. 엔진·렌더러·공용 에디터 소스는 변경하지 않는다. 화면 갱신용 연결도 Game 코드에서 기존 공개 캡처 API로 처리한다. 기본 Viewport 탭이 숨겨져도 SceneCapture가 갱신되도록 하는 보조 뷰포트와 새 연결 코드는 `Game/Source/BabyDoll`과 게임 진입부에 둔다.

## 검증 명령

```powershell
./Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-test
./Binaries/v143/x64/Release/SeonEngine.exe --babydoll-test
./Binaries/v143/x64/Release/SeonEngine.exe --babydoll-scene-test
./Binaries/v143/x64/Release/SeonEngine.exe --lv01-editor-play-test
```

첫 검사는 실제 EditorWorldSession으로 열기·저장·재열기, Play 복제, 배치·재질 반영, 게임 기능, Pause/Resume/Stop, 재실행, 사다리·기어가기 완주·매달림 체력 소진·숨기·소리 사물과 기본 Viewport가 숨겨진 조건의 지속 카메라 갱신·CCTV 출력을 검사한다. 테스트 산출물은 `Intermediate/BabyDoll/Tests`에 기록한다.

2026-12-04 검증: Release 빌드, `--prototype-map-test`의 게임·렌더 통합 검사, `--babydoll-test`, 기존 `--babydoll-scene-test`와 `--lv01-editor-play-test`가 통과했다. 직접 플레이와 수정 후 비교 결과는 [MapPrototypeComparison.md](MapPrototypeComparison.md)에 구분해 기록했다. 별도 `--babydoll-gallery-export-test`는 현재 Gallery에 문 교체 모델이 지정되어 있지 않아 교체 모델 전제 검사 1개가 실패한다. 작업 전 `LV01EditorPlay` 실행 파일에서도 같은 실패를 확인했으며, 기존 Gallery 데이터는 변경하지 않았다.

`--export-prototype-map`은 최초 이전용 변환 명령이다. 현재 Gallery에서 네이티브 맵을 다시 생성하므로 편집한 Map_Prototype에 일상적으로 실행하지 않는다.
