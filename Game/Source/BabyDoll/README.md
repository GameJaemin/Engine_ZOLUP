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
