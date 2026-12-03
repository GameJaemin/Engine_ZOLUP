# BabyDoll 씬 편집

엔진, 렌더러 및 셰이더 변경 없이 BabyDoll 컨텐츠 계층에 연결한 편집 모드다. `--babydoll-editor`로 실제 BabyDoll의 배치와 실행 흐름을 편집한다. 기존 범용 에셋 에디터는 `--editor` 또는 `--asset-editor`로 실행한다.

## 실행

Visual Studio의 **Debug | x64** 또는 **Release | x64**에서 명령 인수를 `--contents`로 지정하고 실행하면 BabyDoll 시작 화면이 열린다. **Begin escape**로 게임을 시작하거나 **Edit scene**으로 Gallery를 열 수 있다. 편집기에서 **Play scene**을 누르면 현재 배치로 플레이하고, **Stop / Return to scene**으로 편집을 계속한다.

Visual Studio에서 `SeonEngine.slnx`를 열고 **Debug | x64**로 빌드한 뒤 **F5** 또는 **Ctrl+F5**를 누른다. 프로젝트 속성의 **Debugging → Command Arguments**에 `--babydoll-editor`, **Working Directory**에 `$(ProjectDir)`를 지정하면 ZOLUP에서 Gallery가 바로 열린다. 이 실행 설정은 로컬 사용자 설정에 저장된다. 일반 게임 시작 화면에서도 **Edit scene**으로 열 수 있다.

저장소 루트에서 실행한다.

```powershell
./Tools/AssetPipeline/EditBabyDoll.ps1
# 소스 변경 후 다시 빌드하여 열기
./Tools/AssetPipeline/EditBabyDoll.ps1 -Build
```

전용 Debug 출력은 `Binaries/v143/x64/ContentEditor/SeonEngine.exe`다. `--babydoll-editor` 인자로 직접 실행하거나 Visual Studio의 디버깅 명령 인수에 지정할 수 있다. 일반 게임의 시작/일시정지 메뉴에서도 **Edit scene**으로 들어갈 수 있다.

## 편집과 플레이

- **v3 조작** — 협동은 S/마침표와 T, 개발용 솔로는 S/D와 오른쪽 클릭을 사용한다. T 또는 오른쪽 클릭을 누른 동안 숨거나 매달리고, 떼면 나온다. 키를 같은 발로 반복하면 이동하면서 삐끗한다.
- **V3 tuning** — 삐끗 시간·속도, 매달리기 회복, 유인 아이템 거리·시간, 접근 포효 범위를 편집한다. **Play scene**에서 미저장 값까지 시험하고, **Save tuning**으로 `Game/Content/BabyDoll/Config/Prototype.json`에 저장한다. 접근 포효는 범위가 확정되기 전까지 기본값 0으로 비활성화한다.
- **신규 기믹 샘플** — Gallery의 대피도, 유리 타일, 화분, 심벌즈 장난감, 유인 아이템을 배치·교체할 수 있다. 같은 동작은 새 모델/박스의 **Attach behavior**에서 선택한다. 샘플 대피도는 Gallery의 지형과 임시 방 이름을 표시한다.
- **소리 기믹** — 유리 타일·화분·심벌즈 장난감·유인 아이템을 선택하면 Inspector의 **Sound gimmick**에서 배치별로 **Override Stitch hearing radius**, **Playback volume**과 **Replacement WAV**를 설정한다. 반경 0cm는 스티치 청각을 끄고, 음량 0%는 재생만 끈다. 100%는 기존 큐 음량이다. 모노 WAV는 `Game/Content` 아래에 두고 **Use browser WAV**로 지정한다. 교체 칸을 비우면 기본 WAV를 쓴다. **Ctrl+S**로 씬에 저장하고 **Play scene**으로 미저장 값도 시험할 수 있다. 공용 기본값과 AI 반응은 `ObjectSounds.json` 및 `AudioCues.json`에 있다.
- 왼쪽 Hierarchy에서 이름으로 검색하거나 씬의 아이콘/메시를 클릭한다. Shift+클릭은 선택에 추가하고 Ctrl+클릭은 해당 항목만 선택 해제한다. 일반 클릭은 단일 선택, 빈 공간 일반 클릭은 전체 선택 해제다. F 또는 Inspector의 Focus로 마지막 선택 위치를 찾는다.
- 우클릭을 누른 채 WASD/QE로 카메라를 이동한다. 씬 위에서 W/E/R로 이동/회전/크기 기즈모를 선택한다. 위치 단위는 cm다.
- Inspector에서 이름·위치·방향·크기와 컨텐츠 속성을 편집한다. 기본적으로 지붕/상층 바닥판을 편집 화면에서만 숨겨 실내를 볼 수 있다. **Hide roofs / upper slabs**를 끄면 전체 외형을 본다. 플레이 중에는 정상적으로 표시한다.
- **Locked exit gate**는 씬에서 직접 선택하고 W로 이동, E로 Y축 회전한다. Inspector의 **Replacement model**로 glTF를, **Open WAV / Close WAV**로 열기·닫기 모노 WAV를 지정한다. 에셋은 `Game/Content`에 두고 Asset browser에서 선택할 수 있다. 비운 음원 필드는 기본 효과음을 사용하며, 교체한 음원은 Gallery에서 같은 효과음 큐를 사용하는 문에 적용된다. 저장하면 일반 게임도 이 씬 파일을 읽는다.
- **Add...**에서 박스, 모델/프리팹, Point/Spot 라이트, 체크포인트, 공간 음향, 순찰점, 충돌 볼륨을 추가한다. Asset browser에서 glTF/프리팹/WAV를 선택하거나 씬의 바닥 평면 위로 드래그한다.
- Delete는 배치를 비활성화한다. 기존 사물도 Undo로 복원할 수 있고, Show deleted를 켜면 다시 선택해 Enabled를 켤 수 있다. 시작점은 종류별 하나를 유지한다.
- Ctrl+Z / Ctrl+Y는 Undo/Redo, Ctrl+S는 저장이다. 기즈모 드래그나 입력 필드 편집 한 번이 하나의 변경으로 기록된다. Ctrl+D는 선택한 객체를 즉시 복제한다. Ctrl+C로 선택 객체의 현재 설정을 복사하고 Ctrl+V로 독립된 객체를 붙여넣는다. 기존 벽·소품·전등·숨기 테이블·물리 상자도 지원한다. Inspector의 Duplicate / Copy / Paste 버튼과 Hierarchy의 우클릭 메뉴에서도 실행할 수 있다.
- **Play scene**은 저장 전 변경도 적용해 실제 게임을 시작하며 현재 선택한 협동 또는 솔로 조작을 사용한다. Esc로 커서를 해제한 뒤 **Stop / Return to scene**을 누르면 편집 배치로 돌아온다. 플레이 중 움직임·파괴·AI·체크포인트 상태는 배치 원본에 반영하지 않는다.

복제/붙여넣기는 복사한 위치에 그대로 생성하고 새 복제본을 즉시 선택한다. Move 기즈모는 기본 50cm의 월드 그리드에 스냅한다. Inspector의 Move grid (cm)에서 간격을 바꾸며, 0이면 자유 이동한다. Show move grid로 선택 위치 높이의 XZ 격자를 표시/숨긴다. Position 숫자 입력은 정밀 배치를 위해 입력한 값을 그대로 사용한다. 이동 간격은 회전·크기 변경에 적용하지 않는다. 복사한 뒤 원본을 수정하거나 삭제해도 복사 당시의 위치·파라미터를 사용한다. 새 배치 ID를 발급하며 원본과 별도로 이동·삭제·저장할 수 있다. 복제와 붙여넣기 각각이 Undo 한 번에 대응한다. 텍스트 입력 중 Ctrl+C/V는 일반 텍스트 편집으로 처리한다. 플레이어/몬스터 시작점은 종류별 한 개라는 기존 제약을 유지한다. 기본 맵의 황동·은색 열쇠는 기존 퀘스트 연결을 유지한다. 새 모델/박스에 Key pickup을 부착한 재사용 열쇠는 여러 개 배치·복제할 수 있다.

## 아이콘과 판정

| 표시 | 의미 | 편집 내용 |
|---|---|---|
| P | 플레이어 시작점 | 새 게임 위치와 시작 방향 |
| M | 몬스터 시작점 | 시작 위치와 방향 |
| R | 순찰점 | 위치와 Route order. 정렬한 순서대로 순찰하며 계단으로 층 사이를 이동한다. 점이 없으면 제자리에 머문다 |
| L | 라이트 | 색·밝기·범위, Spot 원뿔 각도, 근접 소등 여부·반경·깜빡임 시간 |
| D | 출구 문 | 이동·Y축 회전·삭제, 모델·열기/닫기 효과음 교체. 상호작용과 충돌도 함께 반영 |
| E | 탈출 바닥 | 이동·삭제. 프레임과 클리어 판정 함께 이동 |
| T | 특수 이동 구간 | 사다리·기어가기·매달리기 시작점, 도착 오프셋, 상호작용 폭 |
| K | 황동/은색 열쇠 | 위치·활성 여부. 이동한 위치에 실제 획득 판정 반영 |
| C | 체크포인트 | 발동 박스의 반크기, 로컬 부활 오프셋, 부활 방향 |
| S | 공간 음향 | WAV 경로, 반복, 음량, 감쇠 시작/최대 거리, 편집 카메라에서 미리 듣기 |
| X | 별도 충돌 볼륨 | 위치·크기·활성 여부 |
| G | 게임 바닥 영역 | 상층 바닥/계단의 접지 영역, 높이·단수 |

아이콘은 기본적으로 모든 활성 오브젝트에 표시한다. Selected bounds는 선택한 오브젝트의 외곽선·판정 영역만 표시한다. 선택하지 않은 체크포인트·충돌 영역·바닥 영역의 박스는 표시하지 않으며, 순찰 연결선도 선택한 순찰점에 연결된 구간만 표시한다. 주황색은 플레이어/AI가 사용하는 AABB이며, 회전된 외형을 감싸는 보수적인 영역이다. 체크포인트는 파란 박스가 발동 영역이고 청록색 점이 실제 부활 위치다. 선택한 공간 음향은 최소/최대 감쇠 범위, 선택한 라이트는 광원 범위를 표시한다.

배치된 모델/프리팹의 외형과 게임 이동용 충돌은 구분한다. 새 사물의 Gameplay collision과 Collision half size를 설정해야 캐릭터·AI·물리 상자가 그 볼륨에 막힌다. 가져온 프리팹의 물리 컴포넌트는 제거하고 이 명시적인 박스 설정을 사용한다. 숨기 테이블 등 게임 기능이 붙은 사물은 기존 게임용 조립과 연결한다. 모델 배치 후 Inspector의 Attach behavior에서 숨기·열쇠·문·통로 기능을 지정한다.

기본 바닥 타일과 격자는 Ground floor 그룹으로 편집한다. 기존 한 개의 물리 바닥과 게임 접지도 함께 이동/삭제된다. 상층 바닥과 계단 접지는 G 영역으로 관리한다. G 영역은 월드 축에 정렬하며, 복잡한 임의 지형을 자동으로 탐색 지형으로 변환하지 않는다. 기존 숨기 테이블의 상호작용은 이동을 지원하며 회전·크기 변경은 사용하지 않는다.

Play/Save 전에 에셋 경로와 타입, 기본 배치와의 호환성, 물리 바디 64개 제한을 검사한다. Play 시 시작점·부활점·순찰점의 바닥과 겹침도 검사한다. 오류는 상단에 표시하며 현재 편집 내용을 유지한다.

## 저장 구조

기본 저장 파일은 `Game/Content/BabyDoll/Scenes/Gallery.scene.json`이다. 파일이 없으면 현재 프로토타입으로 편집 문서를 생성한다. 기존 씬에 없는 새 기본 배치 항목은 자동으로 병합하며, 기존 위치·파라미터와 명시적으로 삭제한 항목은 유지한다. 저장한 파일은 다음 에디터 실행과 일반 BabyDoll 게임 실행에서 읽는다. 기존 게임용 설정 JSON은 계속 사용한다.

`Prototype.json`의 `sceneFile`은 일반 실행에서 열 맵을 정한다. 기본값은 Gallery다. 편집기에서는 상단 맵 목록에서 **Gallery.scene.json**과 **IndependentSample.scene.json**을 전환할 수 있다. 편집 내용을 유지하려면 먼저 Ctrl+S로 현재 맵을 저장한다.

Gallery는 `babydoll-graybox-1`로 기존 기본 조립을 읽고, `babydoll-independent-1`은 맵의 배치만 사용한다. 독립 맵에서 바닥·벽은 배치로 만들고, **Ground region**으로 보행 바닥을 연결한다. **Player start**, **Checkpoint**의 발동 박스와 로컬 복귀 오프셋, **Chapter exit**의 발동 박스를 배치해 **Play scene**에서 검증한다. 샘플은 입구에서 호박색 체크포인트를 거쳐 녹색 조명이 있는 탈출 지점으로 이어지는 단층 맵이다. 독립 맵의 체크포인트 파일은 맵 파일명과 배치 지문으로 구분한다. [v3 정식 레벨 인계 설계](BabyDollV3ContentAuthoring.md#4-정식-레벨-인계와-전환)

문서는 버전, 기본 맵 ID, 안정적인 배치 ID, 원래 배치의 source 키, Transform과 컨텐츠 파라미터를 저장한다. 기본 맵을 다시 조립한 뒤 이 문서의 변경을 적용하는 형식이므로, 기본 맵 생성 코드를 크게 바꾸면 source 호환성도 검토해야 한다. 삭제한 원래 배치는 Enabled=false로 유지한다. 기존 객체를 복제하면 source 대신 templateSource에 기본 조립 참조를 저장하고 독립된 ID·Transform·설정을 기록한다. 복제된 숨기 테이블의 상호작용/파괴 상태와 물리 상자의 시작 포즈·체크포인트 상태도 게임에 연결한다. templateSource가 없는 기존 씬 파일도 그대로 읽으며, 복제 전 문서의 fingerprint는 유지한다. 파일은 임시 파일 작성 후 교체하며, 잘못된 파일을 읽으면 현재 문서를 교체하지 않는다.

게임 체크포인트는 배치 저장과 별개다. 배치 내용의 fingerprint로 진행 저장을 구분하므로 다른 배치의 과거 위치가 적용되지 않는다. 테스트 플레이는 `Binaries/BabyDollSave/editor-test-<fingerprint>.json`, 일반 플레이는 `scene-<fingerprint>.json`을 사용한다. 기존 `checkpoint.json`은 덮어쓰지 않는다. 체크포인트는 플레이 도중 각 배치당 한 번 발동하며 사망 시 손·문·테이블·진행과 지정한 부활 위치/방향을 복원한다.

## 플레이어와 스티치 모델 및 클립

1. 왼쪽 **Asset browser**를 펼친다. 윈도우 탐색기의 `.gltf` 파일을 안내 문구나 에셋 목록에 놓거나 **Import glTF...**로 선택한다. 프로젝트 외부의 파일은 `Game/Content/BabyDoll/ImportedModels`에 복사된다. glTF가 참조하는 외부 BIN·텍스처는 원본 모델 폴더 또는 하위 폴더에 함께 둔다. 이미 `Game/Content` 안에 있는 모델은 그 경로를 사용한다.
2. Asset browser에서 가져온 모델을 선택하고 상단 **Characters**를 연다. **Player** 또는 **Stitch** 탭에서 **Use selected browser model**을 누른다. 다른 캐릭터에 다른 모델을 쓰려면 창을 닫고 해당 모델을 선택한 뒤 다시 연다.
3. 모델에 포함된 클립을 역할에 배정한다. 두 캐릭터 모두 `idle`, `walk`, `run`을 지정해야 한다. 드롭다운에는 재생 가능한 고유 이름만 표시된다. 선택 동작을 비우면 Idle을 쓰며, Player의 `jog`를 비우면 Walk와 Run으로 전환한다. 필요하면 외형 높이·방향·바닥 오프셋과 Player의 아이템 손 또는 Stitch의 잡힘 카메라 기준 노드를 조정한다.
4. **Save characters**는 `Game/Content/BabyDoll/Config/Characters.json`에 저장한다. **Play scene**은 열린 에디터의 유효한 캐릭터 설정을 적용해 바로 테스트한다. 일반 게임 실행은 저장된 설정을 읽는다. **Restore default**를 누르고 저장하면 해당 캐릭터가 기본 외형으로 돌아간다.

캐릭터 모델과 애니메이션은 같은 `.gltf`에 포함되어 있어야 한다. 이 가져오기 흐름은 외부 BIN을 사용하는 glTF를 지원한다.

## 검증

```powershell
./Binaries/v143/x64/ContentEditor/SeonEngine.exe --babydoll-test
./Binaries/v143/x64/ContentEditor/SeonEngine.exe --babydoll-scene-test
```

첫 검사는 기존 게임 검사와 문서 왕복·잘못된 파일 보존·Undo/Redo·순찰·접지 검사를 실행한다. 두 번째는 실제 DirectX/Jolt/오디오 초기화 후 현재 맵을 조립해 씬 저장·불러오기, 편집/실행 분리, 객체/라이트 삭제·추가, 시작점·광원 파라미터·공간 WAV, 충돌·체크포인트 복귀와 Stop 후 재편집을 검사한다. 검사 파일은 `Intermediate/BabyDoll/Tests`에 기록한다.

맵 생성 전후의 오브젝트를 수집하여 배치 목록을 구성한다. 현재 기본 맵의 구성 오브젝트 592개를 147개 편집 항목(게임 판정과 시작점 포함)으로 관리한다. 바닥 타일·테이블·램프의 자식 메시들은 조립 단위로 선택·이동·삭제한다. 배경과 기존 탈출 표식도 편집 가능하다. 카메라·손에 든 아이템 등의 런타임 표현은 독립 배치가 아니며, 플레이어/몬스터는 시작점 아이콘으로 관리한다.

사다리 T를 이동/삭제하면 연결된 레일·발판도 함께 반영된다. 기어가기 구간은 통과 충돌도 함께 이동/삭제한다. 상층 바닥/계단 G를 이동/삭제하면 연결된 바닥/계단 외형도 함께 반영된다. 자식 배치를 개별 이동할 수도 있으며, 상위 구간 삭제 시 숨겨진 항목은 Show deleted로 확인한다.

시작점도 삭제하고 Add로 다시 만들 수 있다. 편집 중 불완전한 배치도 저장할 수 있으며, Play 시 플레이어 시작점과 접지·겹침을 검사한다. 몬스터 시작점이 없으면 몬스터 외형·AI·관련 효과를 비활성화한다. 문·탈출 목표는 기존 단일 게임 규칙에 연결되므로 이동·삭제를 지원하고 복제는 제한한다.

다중 선택 상태에서 Move 기즈모를 움직이면 마지막 선택 항목을 기준으로 그리드에 맞춘 동일 이동량을 전체에 적용하므로 상대 위치를 유지한다. 연결된 판정 구간과 외형을 함께 선택해도 이동량이 중복되지 않는다. 다중 선택은 이동을 지원하며 회전/크기는 단일 선택에서 편집한다. 선택한 모든 항목의 외곽선만 표시한다.

Ctrl+D는 선택 전체를 제자리 복제하고 새 복제본 전체를 선택한다. Ctrl+C/V도 그룹의 월드 위치를 보관하여 상대 위치 그대로 복사/붙여넣기한다. Delete는 선택 전체를 삭제하며, 그룹 이동·복제·붙여넣기·삭제 각각을 Undo/Redo 한 번으로 처리한다. 기본 맵의 퀘스트 문·열쇠·시작점 등 기존 단일 게임 규칙으로 복제가 제한된 항목이 그룹에 포함되면 이유를 표시하고 그룹 복제를 전체 취소한다.

계단 아래는 계단 단 두께(기본 20cm)와 몸체 반경·높이를 기준으로 통과 여부를 판단한다. 머리 위 여유가 충분한 높은 부분은 아래로 통과하고 낮은 부분은 막히며, 계단 위 보행은 유지한다. 계단 단을 선택한 Inspector의 Select stair support region 버튼으로 G 접지 영역을 선택하면 주황색 단별 외곽선으로 판정 형태를 확인할 수 있다. 계단 영역을 이동·삭제하면 이 판정도 함께 이동·삭제된다.

## 재사용 가능한 콘텐츠 오브젝트

1. Asset browser에서 glTF 또는 엔진 모델 프리팹을 선택하고 씬에 끌어 놓는다. 박스로 먼저 기능을 구성해도 된다.
2. 단일 선택 Inspector의 Gameplay behavior → Attach behavior에서 Hiding space / Key pickup / Door / Passage를 지정한다. 선택한 기능은 외형 모델과 독립적으로 저장한다.
3. Visual model replacement에서 Replacement model을 입력하거나 Replace with browser model을 누른다. Visual offset / rotation / scale로 외형만 맞추고 충돌·상호작용 위치는 유지한다. Original visual은 기본 모델로 되돌린다.
4. Entry / interaction point, Hidden position, Exit position과 Collision center는 오브젝트 로컬 좌표(cm)다. Move anchor를 Entry / Hide / Exit / Collision center로 바꾸면 씬의 이동 기즈모와 그리드로 해당 기준점을 조정할 수 있다. Object를 고르면 오브젝트 전체를 이동한다. 선택한 오브젝트에 기준점·연결선·상호작용 범위를 표시한다.
5. Prefab name을 입력하고 Save content prefab을 누르면 Game/Content/BabyDoll/ContentPrefabs/<name>.content.json에 원자적으로 저장한다. Asset browser를 Refresh한 뒤 끌어 놓거나, 저장 직후 왼쪽의 Place content prefab을 누르면 새 배치 ID로 재사용한다. 새 인스턴스는 설정의 사본이며 이후 원본 프리팹 수정이 기존 배치에 자동 전파되지는 않는다.

Hiding space는 진입 범위, 숨는 위치, 탈출 위치, 충돌 박스, 추격 중 안전 사용 횟수, 사용 후 파괴 가능 여부를 설정한다. 숨기/문에는 Gameplay collision이 필요하다. 숨기 판정은 45cm 이하의 낮은 통과 높이를 허용하며, 탈출점은 실제 바닥과 이동 가능 여부를 확인한다. 파괴 시 외형·물리 형상을 방 아래로 치우고 이동 판정도 해제하며 새 게임/체크포인트에서 복원한다.

Key pickup의 Key ID와 Door의 Required key ID를 맞춘다. 새 콘텐츠는 기본 ID 3부터 시작하며 기본 맵 퀘스트의 ID 1·2와 구분한다. 배치 ID별로 획득·잠금·개폐 상태를 기록한다. v3 프로토타입은 아이템을 한 개 들 수 있으며, 잠긴 문을 처음 열 때 사용한 열쇠를 소모한다. 같은 열쇠 ID를 요구하는 문을 여러 개 배치하는 경우, 필요한 수만큼 열쇠 배치와 동선을 확보한다. Required key ID가 0이면 열쇠 없이 사용한다.

문은 Initially locked, Door open offset, Door open yaw, Open seconds를 설정한다. 오브젝트 원점을 경첩으로 사용하고 모델만 Visual offset으로 맞춘다. 회전문은 Open offset을 0으로, 미닫이문은 Open yaw를 0으로 두면 된다. Passage는 Ladder / Crawl / Hanging bar와 로컬 진입·도착점, 상호작용 범위를 지정한다. 기존 특수 이동 컴포넌트에 연결하여 플레이에서도 동작한다.

기본 맵의 퀘스트 열쇠·출구 문·숨기 테이블도 Replacement model로 외형을 교체할 수 있다. 이 항목들은 기존 퀘스트 조립을 유지한다. 새 기능과 다중 배치에는 별도의 모델/박스를 생성해 Attach behavior를 사용한다. 콘텐츠 프리팹은 이 독립 배치에서 저장한다. 열쇠 획득, 문 잠금·개방 진행, 숨기 공간 사용 횟수·파괴 상태를 체크포인트에 배치 ID별로 기록한다. 기존 씬 파일과 기존 체크포인트도 계속 읽는다.
