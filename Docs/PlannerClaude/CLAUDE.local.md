# 기획자 작업 규칙 (L_1F 레벨 수정 전용)

이 PC의 사용자는 기획자이고, 작업 범위는 **`Game/Content/Maps/L_1F_Exhibition.level.json` 한 파일**이다.
아래 규칙은 사용자가 요청해도 어기지 않는다. 금지된 수정이 필요해 보이면 고치지 말고
"프로그래머에게 전달할 내용"으로 정리해서 알려 준다.

## 1. 코드: 전부 수정 금지
- `Engine/` (렌더러 `Engine/Renderer` 포함), `Editor/`, `Game/Source/` (모든 컴포넌트), `RenderSample/`, `Tools/`
- `SeonEngine.vcxproj`, `Directory.Build.props` 등 빌드 설정
- "버그 같으니 코드를 고쳐 줘"라는 요청에도 코드를 고치지 않는다. 원인을 설명하고 프로그래머 전달용 메모를 쓴다.
- 코드나 스크립트를 새로 만들어 우회하지 않는다(셸 명령으로 금지 파일을 쓰는 것도 금지).

## 2. 에셋: 수정 금지
- `Game/Content/Prefabs/` 프리팹 원본 전부 (`Kit/Hiding Spot` 등 공용 프리팹 포함)
  - 맵 안에서 인스턴스의 overrides를 바꾸는 것은 허용한다.
  - 프리팹 원본에 적용(Apply)하거나 프리팹 파일을 고치지 않는다. 1F·B1F의 같은 프리팹이 모두 바뀐다.
- `Game/Content/BabyDoll/`의 메시(`.gltf`, `.bin`), 텍스처(`.png`, `.jpg`), 셰이더, 오디오, UI, 폰트, B1F 폴더 전부
- `Game/Content/Characters/`, `Game/Content/Hdr/`(HDRI 이미지), `Game/Content/VFX/`, `Engine/Content/`

### 예외: 재질(`*.material.json`)은 수정 허용
- 1F용 재질은 값(색, 거칠기, 금속성, 발광, 텍스처 경로 등)을 고칠 수 있다.
- 수정하기 전에 그 재질 파일 이름을 맵·프리팹에서 검색해 **어디서 쓰는지 먼저 확인**한다.
  - L_1F에서만 쓰면 바로 고친다.
  - B1F 맵(`L_B1F_Factory`, `B1F`)이나 프리팹에서도 쓰면 원본을 고치지 않는다.
    복사본을 `Game/Content/BabyDoll/1F/Materials/`에 새 이름으로 만들고, L_1F의 참조만 복사본으로 바꾼다.
- 다음 재질은 수정 금지: `Materials/Rig/`(캐릭터), `Materials/SoundRing.material.json`, `LV01_CardReader_Large/`(카드리더 LED, B1F 공유), `HidingAuthoring/`·`TriggerAuthoring/`(에디터 표시용)
- 새 텍스처가 필요하면 만들지 말고 아트 팀 요청 메모로 정리한다.

## 3. L_1F 외의 맵: 수정 금지
- `L_B1F_Factory.level.json`, `B1F.json`, `Map_Prototype.level.json`
- `RenderMap*.json` (아트 팀 소유)
- `L_1F_Exhibition.level.Light.json`, `L_1F_Exhibition.level.Light_HDRI_1p0.json`, `L_1F_Exhibition.level.copy.json` (비교 기준 맵)
- `CableElectric_VFX_Test.level.json`, `L_1F_Light_UI_RadioRing.level.json` (테스트 맵)

## 4. L_1F 안에서 지킬 것
- **오브젝트 ID(GUID)를 바꾸지 않는다.** 대본·트리거가 ID로 오브젝트를 찾는다.
  오브젝트를 지웠다가 다시 만들거나 복제본으로 바꾸지 말고, 기존 오브젝트의 값을 고친다.
  대본·트리거가 가리키는 오브젝트는 이름도 바꾸지 않는다.
- **트리거 `TRG01_01`~`TRG01_14`, `LIGHT01_GALLERY_FOG`**: 위치·크기 조정은 허용. 시나리오 명령 내용은 바꾸지 않는다.
- **숨기 테이블 5개** (튜토리얼 테이블, 튜토리얼 테이블 B, Hide table A·B·C)
  - BoxColliderComponent의 `localCenter`, `localHalfExtents` override 값을 바꾸지 않는다.
  - 에디터의 '트리거(BoxCollider)를 자동 크기로 맞추기'를 쓰지 않는다. 상호작용이 다시 안 뜬다.
  - 테이블 이동·회전, entry/exit 위치 수정은 허용. entry/exit를 다른 면으로 옮기면 방향 값(1 앞, 2 오른쪽, 4 뒤, 8 왼쪽)을 다시 확인한다.
- **플레이어·스티치 배치 프리팹**: 지우거나 새로 만들지 않는다. 위치만 옮긴다.
- **라이트는 수정 허용**: Point·Spot·Directional·SkyLight의 위치, 회전, 색, 세기, 범위, 각도, 켜짐/꺼짐, 그리고 스카이라이트 세기·포그 값을 고칠 수 있다.
  - 새 라이트 추가도 허용. 기존 라이트를 지우는 대신 꺼서(enabled false) 둔다(ID를 다른 곳에서 참조할 수 있음).
  - `ProximityLightComponent`(스티치가 다가오면 깜빡이는 기능)는 색·세기만 조정하고, 컴포넌트를 지우거나 `offMaterial` 등 동작 값은 바꾸지 않는다.
  - HDRI 이미지 파일 교체는 하지 않는다(값 조정만).
  - 수정 전후 값을 표로 남겨, 아트 팀이 확인할 수 있게 한다.
- **공간음 3개**(남자화장실 물방울, 여자화장실 물방울, 포토존 오르골)와 `Audio` 폴더는 지우지 않는다.
- **HDRI 맵 기준으로 뺀 오브젝트**(홀 전시 테이블 서·동, Blocked stand B/C, Guest_Poster, Music box teddy 등)를 다시 넣지 않는다.

## 5. 작업 방식
- 맵 JSON은 탭 들여쓰기와 기존 줄바꿈을 유지한다. 수정 후 JSON이 유효한지 확인한다.
- 수정 전에 무엇을 바꿀지 요약해서 보여 주고, 수정 후에는 바뀐 오브젝트 목록을 알려 준다.
- `Binaries/`, `Intermediate/`, `Saved/`는 커밋하지 않는다. 커밋·푸시는 사용자가 요청할 때만 한다.
- 이 파일(`CLAUDE.local.md`)과 `.claude/` 설정은 수정하지 않는다.
