# Map_Prototype

현재 프로토타입은 최신 에디터의 **Map_Prototype v4**이다. [v4 규칙과 도움 설정](BabyDollV4Prototype.md)을 함께 확인한다.

## 실행과 편집

인자 없이 실행하면 `Game/Content/Maps/Map_Prototype.level.json`의 타이틀 화면부터 시작한다. 저장이 있으면 계속하기가 표시되고, 게임 시작 또는 계속하기를 선택하면 카메라 이동·일어나기 연출 뒤 플레이한다. 타이틀의 방향키·W/S는 메뉴만 움직이고 게임 진행은 멈춘다. `--windowed`로 창 모드 실행, F11로 전체 화면을 전환한다.

편집할 때는 `--editor`로 에디터를 연다. Content Browser에서 같은 맵을 열고 기본 툴바의 Play로 실행한다. 에디터의 Play / Pause / Stop 경로는 별도로 유지한다. `--game-start-test`는 게임 전용 실행 경로의 타이틀 대기·설정 복귀·시작 전환을 검사한다.

Hierarchy에서 배치 루트를 선택해 Transform을 바꾼다. 게임 기능은 `PrototypePlacementComponent`, 자식의 외형은 기본 Mesh / Material / Light 컴포넌트로 편집한다. 저장·Undo/Redo는 최신 에디터 기능을 사용한다. `Map_Prototype session`의 `PrototypeMapComponent`에서 도움 방식 A/B/C, 발동 사망 횟수, 입력 무시 횟수, 소리 배율 및 대피도 일시정지 여부를 설정한다. 기본 도움 방식은 A다.

Play는 에디터가 소유하는 복제 월드에서 실행된다. 배치 Transform, 게임 설정, 자식 메시·재질·광원 설정을 실행 객체에 적용하며, Stop 후 원래 편집 월드로 돌아간다. 작은 화면에는 간소화 HUD를 표시하고 320×180보다 작으면 확대를 안내한다. 기본 Viewport 탭이 숨겨져도 Game 측 캡처 연결이 게임 화면과 CCTV를 갱신한다.

## 구형 경로 제거

`--contents` 독립 장면과 Gallery / IndependentSample 저장 파일, 콘텐츠 프로그래머용 전용 에디터 및 외부 콘텐츠 도구, 최초 맵 변환기와 전용 테스트를 제거했다. 해당 명령을 지정하면 종료 코드 2와 최신 에디터 사용 안내를 반환한다. 구형 LAN 입력 재실행 경로도 제거했다.

Map_Prototype의 배치 파일, v4 게임 규칙, 캐릭터·효과음·튜닝·재질 및 LAN 상태 동기화는 유지한다. 기본 조립과 게임 판정에 필요한 Game 런타임 코드는 네이티브 배치가 참조하므로 남긴다. 엔진·렌더러·공용 에디터 소스는 변경하지 않는다. 맵 체크포인트는 `Binaries/BabyDollSave/map-prototype-<fingerprint>.json`으로 구분한다. Play 재시작 시 저장 상태를 자동 로드하지 않는다.

## LAN

두 PC에서 같은 빌드와 맵·도움 설정을 사용한다. Play 후 Controls / Settings에서 Online co-op을 선택한다. 호스트가 방을 열고 참가자가 표시된 IPv4로 연결한다. 호스트는 S 왼발 / T 상호작용, 참가자는 S 또는 Period 오른발 / 마우스 시야를 담당한다. 호스트가 v4 진행·사물·물리·카메라 상태와 소리 이벤트를 전송하고 참가자가 상태 해시로 확인한다. 다른 맵 또는 설정은 연결을 거절한다.

## 검증 명령

```powershell
./Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-test
./Binaries/v143/x64/Release/SeonEngine.exe --babydoll-test
./Binaries/v143/x64/Release/SeonEngine.exe --lv01-editor-play-test
```

LAN은 별도 프로세스에서 다음 명령을 각각 실행한다.

```powershell
./Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-net-test --net-host --net-autotest=22
./Binaries/v143/x64/Release/SeonEngine.exe --prototype-map-net-test --net-join=127.0.0.1 --net-autotest=22
```

네이티브 검사는 실제 EditorWorldSession의 맵 열기·저장·재열기, Play 복제, 배치·재질 반영, v4 게임 기능, 화면·CCTV 갱신, Pause / Resume / Stop 및 재실행을 확인한다. LAN 검사는 18개 상태, 일시정지, 재접속과 상태 해시를 확인한다. 동일 PC 두 프로세스 검사는 서로 다른 PC의 방화벽·무선 환경을 포함하지 않는다. 이전 장면과의 비교 기록은 [과거 검증 이력](MapPrototypeComparison.md)이다.
