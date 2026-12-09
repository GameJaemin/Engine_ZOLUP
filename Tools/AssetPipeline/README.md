# AssetPipeline

FBX를 현재 SeonEngine에서 읽을 수 있는 외부 리소스 glTF 2.0으로 변환합니다. 엔진과 렌더러 소스, 게임 시작 맵은 변경하지 않습니다. Blender를 백그라운드로 실행하는 독립 콘텐츠 도구입니다.

## 실행

Blender 5.1에서 검증했습니다. Blender는 PATH 또는 `Program Files/Blender Foundation`에서 찾습니다. 다른 위치라면 `-Blender`로 실행 파일을 지정합니다. Python이나 pip 패키지는 별도로 설치하지 않습니다.

저장소 루트의 PowerShell에서 실행합니다.

```powershell
.\Tools\AssetPipeline\ConvertAsset.ps1 -Recipe .\Tools\AssetPipeline\Recipes\Doll.json
```

이미 도구가 생성한 자산을 재변환할 때만 `-Force`를 추가합니다. 이전 결과물의 해시가 바뀌었다면 `-Force`로도 덮어쓰지 않습니다. 수정본을 다른 위치에 보관한 뒤 다시 변환해야 합니다. 원본 FBX는 읽기만 합니다.

## 파일 배치

| 위치 | 역할 |
| --- | --- |
| `Scripts/convert_asset.py` | FBX import, 스킨 정리, 클립 연결, 제한적 리타깃, glTF export, 게시 |
| `Scripts/gltf_asset.py` | 외부 glTF 읽기, 클립 통합, 재질별 메시 분리, 호환성 검사 |
| `Profiles/SeonEngine.json` | 현재 엔진의 뼈/가중치/보간 제한 |
| `Recipes/*.json` | 원본 경로, 출력 위치, 클립 설정 |
| `Intermediate/AssetPipeline/<자산>/` | 실행별 임시 결과, 최신 `Report.json` |
| `Game/Content/<설정한 경로>/` | 검증에 통과한 최종 자산 |

출력에는 `<이름>.gltf`, `<이름>.bin`, 필요한 PNG 텍스처, `AssetDefinition.json`, `AssetManifest.json`이 포함됩니다. Definition은 클립 이름과 길이의 도구 메타데이터이며 기존 엔진이 자동으로 읽는 캐릭터 설정 파일은 아닙니다. Manifest에는 원본 SHA-256, 설정, Blender 버전, 검증 결과와 출력 해시를 기록합니다. 저장소 상대 경로는 `/`를 사용합니다.

출력 폴더는 `Game/Content` 하위여야 합니다. 검증 실패 시 기존 게시 결과는 유지됩니다. 검증 후 파일 복사 중 프로세스 종료나 디스크 오류에 대한 디렉터리 단위 트랜잭션은 제공하지 않습니다. 재변환 시 사용하지 않게 된 이전 파일은 자동 삭제하지 않습니다.

## 일반 Static/Skeletal FBX

```json
{
  "schemaVersion": 1,
  "name": "Prop",
  "source": "D:/TestAsset/Prop.fbx",
  "output": "Game/Content/Meshes/Prop",
  "sampleRate": 30,
  "includeSourceAnimations": true,
  "clips": []
}
```

원본 상대 경로는 recipe 파일 위치를 기준으로 해석합니다. 출력 경로는 저장소 루트 기준입니다. 도구를 다른 프로젝트로 옮길 때 원본 경로와 출력 설정을 변경합니다.

실제 armature 연결과 유효한 뼈 가중치가 있는 메시를 Skeletal로, 나머지는 Static으로 분류합니다. 한 FBX에 두 종류가 있으면 `mixed`로 보고합니다. 가중치가 전혀 없는 armature modifier는 제거하고 Static으로 내보냅니다. 일부 정점만 가중치가 없는 스킨 메시, 복수 armature modifier는 실패합니다.

다중 재질 메시의 primitive를 각각 독립 메시로 분리하고 원래 Transform/애니메이션 대상 노드 아래에 연결합니다. 현재 엔진이 메시마다 첫 primitive만 읽는 제한으로 면이 누락되는 것을 방지합니다. 스킨은 정점당 최대 4개 영향만 남기고 정규화합니다. 잘라낸 영향 수는 경고에 기록합니다.

## .blend 원본 (리그 + 내장 액션)

`source`에 `.blend`를 지정하면 파일의 객체와 액션을 읽습니다(원본은 수정하지 않음). `source` 없이 `action`만 적은 클립은 같은 리그의 내장 액션을 그대로 내보내며 스켈레톤 비교·리타깃을 하지 않습니다. 예: `Recipes/Doll.json` (플레이어 Doll, 22개 클립).

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.1\blender.exe' --background --factory-startup --python-exit-code 1 --python .\Tools\AssetPipeline\Scripts\convert_asset.py -- --recipe .\Tools\AssetPipeline\Recipes\Doll.json --root . --force
```

게임은 `Game/Content/BabyDoll/Config/Characters.json`의 `player` 항목으로 모델과 역할별 클립(idle/walk/jog/run/scared/stumble/stumbleRight/interact/hide/hideExit/crawl/wake)을 연결합니다. 확인용 캡처: `SeonEngine.exe --player-character-capture` → `Intermediate/PlayerCharacter_*.rgba`.

## 외부 애니메이션 연결

기준 FBX의 메시와 스켈레톤을 한 번 내보낸 뒤, 외부 FBX의 활성 액션을 같은 타깃 리그에서 export하고 애니메이션 채널만 최종 파일에 합칩니다. 메시를 클립 수만큼 중복 저장하지 않습니다. 뼈 연결은 이름과 부모 계층으로 검사하며 원본 파일의 노드 번호를 그대로 교환하지 않습니다.

```json
{
  "schemaVersion": 1,
  "name": "Character",
  "source": "D:/Assets/Character.fbx",
  "output": "Game/Content/Characters/Character",
  "sampleRate": 30,
  "includeSourceAnimations": false,
  "clips": [
    {
      "name": "Walk",
      "source": "D:/Assets/Walk.fbx",
      "retarget": "none"
    }
  ]
}
```

외부 클립은 타깃 armature 하나와 외부 FBX의 활성 액션 하나를 지원합니다. 여러 take나 여러 활성 액션이 있으면 조용히 일부만 선택하지 않고 실패합니다. `action`으로 활성 액션 이름을 확인할 수 있지만 다른 take를 자동 선택하지는 않습니다. 기준 FBX의 활성 객체 애니메이션은 `includeSourceAnimations=true`일 때 포함하며, 비활성 take가 있으면 파일을 나누도록 안내합니다.

클립은 0초부터 시작하고 `sampleRate`에 맞춰 재샘플링하며 마지막 키도 유지합니다. FBX 자체 프레임률에 따라 import/export한 뒤 시간 단위로 재샘플링하므로 재생 시간을 변경하지 않습니다. 같은 노드의 TRS 채널은 동일 시각 배열을 사용하며 쿼터니언은 최단 경로 slerp로 보간합니다.

Mixamo 리그(뼈 이름 `mixamorig:*`)를 변환할 때는 다음 옵션을 씁니다.

- `allowRootRestTranslation=true`: 단일 루트 스켈레톤의 공통 기준 위치 차이를 허용합니다. 오프셋을 보고서에 남깁니다.
- `retarget="restRotation"`: 같은 이름/계층, 뼈 길이 차이 1% 이내에서 모델 공간 회전의 기준 자세 차이를 보정하고 타깃 뼈 길이를 유지해 베이크합니다. 기본값 `none`은 기준 행렬까지 일치해야 합니다.
- `inPlaceBone="mixamorig:Hips"`: 부모 변환을 반영한 glTF 월드 XZ 이동만 제거하고 골반 높이 변화는 보존합니다. 지정한 뼈의 조상이 애니메이션되면 실패합니다.

`restRotation`은 다른 체형/계층을 위한 범용 리타깃이나 IK/발 고정 기능이 아닙니다. 부모가 있는 armature, armature 객체 자체의 이동 애니메이션, 다른 뼈 비율은 별도 DCC 작업이 필요합니다. 변환 후 관절과 발 미끄러짐은 콘텐츠 측에서 시각 확인해야 합니다.

## 엔진 호환성과 제한

- 외부 `.bin`과 PNG를 참조하는 `.gltf`만 출력합니다. `.glb`, data URI, 압축/필수 확장, sparse accessor를 사용하지 않습니다.
- glTF의 표준 미터/Y-up 좌표계를 유지합니다. 엔진의 cm/왼손 변환을 중복 적용하지 않습니다.
- 인덱스가 있는 삼각형, POSITION/NORMAL과 float UV, 최대 512개 뼈, JOINTS_0/WEIGHTS_0만 사용합니다.
- LINEAR/float 키로 베이크하고 엔진이 무시하는 채널 시각 불일치를 검사합니다.
- 뼈 하위의 메시 객체는 현재 프리팹 생성에서 누락되므로 실패시킵니다.
- Shape key와 armature 외 modifier는 명시적 베이크가 필요하므로 실패시킵니다.
- 텍스처는 PNG와 ASCII 파일명으로 정리합니다. 원본 텍스처가 없으면 실패합니다.
- 알파 입력에 연결된 이미지가 전부 불투명(1.0)이면 연결을 끊고 OPAQUE로 내보냅니다. 엔진의 BLEND 재질은 깊이를 쓰지 않아 메시 뒤편이 비쳐 보이기 때문입니다. 보고서에 경고로 남깁니다.
- alpha MASK, doubleSided, 추가 재질 확장은 엔진에서 동일하게 표현되지 않을 수 있어 경고합니다. 임의의 FBX 셰이더나 절차적 재질을 PBR로 베이크하지 않습니다.

이 도구는 자산을 준비합니다. 이동/충돌/카메라/Idle-Walk-Run 블렌딩 구현은 포함하지 않습니다. 프로필 수치 변경만으로 엔진이 새 포맷을 지원하게 되지는 않습니다. 엔진이 바뀌면 export/validator 규칙도 함께 갱신해야 합니다.

## 검증

일반 Python 3.11 이상 또는 Blender 번들 Python으로 호환성 검사를 단독 실행할 수 있습니다.

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.1\5.1\python\bin\python.exe' .\Tools\AssetPipeline\Scripts\gltf_asset.py .\Game\Content\Characters\Doll\Doll.gltf
```

Blender 통합 테스트는 실제 FBX fixture를 만들어 Static/혼합/다중 재질/실패 보호/인플레이스/기준 자세 보정을 검증합니다. 결과는 `Intermediate/AssetPipeline/Tests/Results.json`에 남깁니다. 테스트 데이터는 `Intermediate` 안의 독립 워크스페이스에만 생성합니다.

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.1\blender.exe' --background --factory-startup --python-exit-code 1 --python .\Tools\AssetPipeline\Tests\run_integration.py
```

실제 엔진 로더 검증은 Visual Studio C++ 도구로 별도 probe를 빌드합니다. 엔진 프로젝트 파일과 소스는 변경하지 않으며 렌더러도 링크하지 않습니다.

```powershell
.\Tools\AssetPipeline\Tests\TestEngineImport.ps1 -Assets @('.\Game\Content\Characters\Doll\Doll.gltf')
```

probe 성공은 실제 엔진의 메시/스킨/클립 로딩과 중간 시각 샘플링 성공을 뜻합니다. 게임 화면의 조명, 재질 일치, GPU 스키닝, 캐릭터 조작감까지 검증한 것은 아닙니다.

Blender exporter 설정은 [Blender 5.1 API](https://docs.blender.org/api/5.1/bpy.ops.export_scene.html)를 기준으로 합니다.

## LV01 에디터 Play 전달

이번 Game 소스와 `Game/Content/Maps/LV01_Exhibition.level.json`을 함께 Git에 반영해야 합니다. 레벨은 기존 공용 Box·VoxelDoll·Stitch 에셋을 참조합니다. `Binaries`와 `Intermediate`는 빌드/검증 출력이므로 Git 전달 대상이 아닙니다. Engine·Editor 소스 변경은 없습니다.

받는 사람은 프로젝트 루트에서 다음 명령으로 Release x64 빌드 후 에디터를 실행합니다. 기존 Visual Studio 프로젝트 빌드 환경은 준비되어 있어야 합니다.

```powershell
.\Tools\AssetPipeline\EditLV01.ps1 -Build
```

1. Content Browser의 `Game/Content/Maps/LV01_Exhibition.level.json`을 더블클릭합니다.
2. 에디터 상단 Play를 누르면 게임 콘텐츠가 제공하는 `LV01 Play` 창이 열립니다.
3. 창 안에서 WASD로 이동합니다. 화면을 클릭하면 마우스로 시점을 돌릴 수 있습니다. Esc로 마우스를 해제하고 에디터 버튼을 누를 수 있습니다.
4. V는 1인칭/3인칭, Tab은 전체 보기, R은 해당 맵의 시작 위치 복귀입니다. Go to room으로 원본 가구 배치 때문에 막힌 구역도 살펴볼 수 있습니다.
5. 에디터 Pause/Play는 일시정지/재개, Stop은 Play 복사본을 버리고 원본 편집 상태로 돌아갑니다. 맵을 수정하거나 다른 맵으로 바꿀 때는 먼저 Stop합니다.

`LevelEditorPlayComponent`는 레벨에 저장된 플레이어 Transform 참조를 사용합니다. 맵을 복사하거나 파일명을 바꿔도 해당 맵의 현재 배치에서 시작하며, 별도의 고정 LV01 파일을 다시 읽지 않습니다. 다른 맵에서도 이 플레이 기능을 쓰려면 플레이어와 해당 참조가 연결된 조작 카메라 컴포넌트가 포함되어야 합니다. 일반 에디터 Scene 뷰의 카메라는 원래 기능을 유지하며, 곰돌이 카메라는 `LV01 Play` 창에 표시합니다.

연결 소스는 `GameMain.cpp`, `LevelEditorApplication.h`, `LevelEditorPlayComponent.h`이며 기존 게임 콘텐츠 헤더도 함께 반영합니다. 현재 레벨은 이 게임 타입을 포함하므로 새 빌드가 필요합니다. `--lv01-play` 독립 탐색 모드도 계속 사용할 수 있습니다.

에디터 툴바와 동일한 세션 API를 사용한 네이티브 검증:

```powershell
.\Binaries\v143\x64\LevelEditor\SeonEngine.exe --lv01-editor-play-test
```

검증은 레벨 열기, Play, 입력 이동, 실제 문·벽·가구 충돌, Pause/Resume, Stop, 편집 원본 보존, 저장 후 파일명/시작 위치를 바꾼 맵의 재실행, 게임 카메라 렌더를 확인합니다. UI 자동화는 사용하지 않습니다.

## 기획에서 아트로 전달할 때의 충돌 규칙

이동·카메라 충돌은 `LevelCollisionBoxComponent`의 저장된 상자와 역할로 계산합니다. 렌더 메시의 정점·에셋 경로·오브젝트 이름·폴더 이름을 읽어 추정하지 않습니다. 현재 맵에는 236개 충돌 상자와 플레이어의 `LevelWalkBodyComponent`가 저장되어 있습니다. 별도 충돌 파일은 필요하지 않습니다.

- **메시 이동:** 메시가 붙은 오브젝트의 Transform을 이동하면 같은 오브젝트의 충돌도 이동합니다. 부모 Transform 변경도 반영합니다. Play 중의 이동 역시 다음 Tick에 반영됩니다.
- **아트 교체:** 같은 오브젝트의 `StaticMeshComponent`에서 Mesh/Material을 교체합니다. 충돌 크기는 그대로 남습니다. 시각 메시 컴포넌트만 제거해도 충돌은 유지됩니다. 오브젝트 자체나 `LevelCollisionBoxComponent`를 삭제하면 그 충돌도 삭제됩니다.
- **기획에서 치수 변경:** `Collision center (cm)`와 `Collision half size (cm)`를 수정합니다. 반크기 50은 Transform 적용 전 전체 크기 100cm입니다. 오브젝트의 Scale을 바꾸면 외형과 충돌에 함께 적용됩니다. 메시 에셋 자체의 크기 변경은 충돌 크기를 자동 변경하지 않습니다.
- **역할:** Walkable Floor는 바닥 지지, Blocks Movement는 보행 차단, Blocks Camera는 카메라 차단입니다. 세 역할은 독립적으로 설정합니다. Area Name은 Go to room에 표시할 공간 이름이며 폴더와 무관합니다.
- **플레이어:** 높이·반경·눈높이는 `LevelWalkBodyComponent`의 Height/Radius/Eye Height(cm)에 저장됩니다. 외형이나 이름을 바꿔도 이 값과 조작 카메라의 Player 참조는 유지합니다.
- **파일 전달:** Stop 후 레벨 JSON을 저장해 전달합니다. 받는 사람은 이번 Game 소스가 포함된 빌드를 사용해야 합니다. 새 아트 에셋은 별도로 같은 프로젝트의 Git에 반영하고 상대 경로를 유지합니다.

충돌 상자는 오브젝트/부모 Transform으로 변환된 월드 축 정렬 범위로 판정합니다. 축에 비스듬한 회전에서는 외곽 범위가 넓어지는 보수적인 판정입니다. 기존 LV01의 직각 벽·가구 배치는 원래 치수를 유지합니다.

레거시 그레이박스에서 충돌 데이터를 처음 분리할 때만 `SeparateLV01Collision.mjs`를 사용합니다. 변환 시 기존 분류를 읽지만 실행 중에는 분류를 사용하지 않습니다. 이미 작성된 충돌 치수는 변환 도구를 다시 실행해도 덮어쓰지 않습니다. 일반적인 기획·아트 편집은 에디터에서 저장하면 됩니다.

테스트는 모든 메시를 다른 에셋으로 교체하고, 시각 컴포넌트를 하나 제거하고, 모든 오브젝트/폴더 이름을 바꾼 뒤 저장·재로드하여 충돌 상자 전부와 14개 공간이 유지되는지 확인합니다. Play 중 메시 오브젝트를 옮겼을 때 이전 위치의 충돌이 사라지고 새 위치에 생기는 것도 확인합니다. `EditLV01.ps1`의 전용 출력 폴더는 기존에 열어 둔 Release 실행 파일을 덮어쓰지 않습니다.

## HTML과 같은 상단 방향

최종 LV01은 실제 월드 좌표를 `X = HTML x`, `Z = -HTML y`(cm)로 배치합니다. 사진을 반전해 맞춘 것이 아닙니다. 파일을 열면 게임 콘텐츠가 제공하는 `HTML Top View` 창이 실제 엔진 장면을 HTML 방향의 상단 시점으로 계속 보여 줍니다. 저장된 `Overview - orthographic` 카메라가 같은 기준 시점이며, 에디터 Play의 Whole map/Tab에서도 사용합니다. 수장고는 왼쪽 아래, 화장실은 왼쪽 위, 고객 휴게실은 오른쪽 위, 직원 휴게실은 오른쪽에 보입니다. 기존 편집 Scene 뷰의 개인 카메라 회전은 유지합니다.

캐릭터, 가구, 벽, 문, 바닥, 이동 충돌의 배치 방향을 함께 바꿨으며 크기·간격은 유지합니다. HTML에 없는 맵 밖 캐릭터 비교대와 1m 큐브는 최종 레벨에서 제거했습니다. `htmlYToNegativeZ`는 이 좌표 규칙을 기록하는 읽기 전용 레벨 설정입니다. 엔진·에디터 코드는 변경하지 않습니다.

## 프로토타입 3인칭 카메라와 곰돌이 기본 동작

에디터 Play와 독립 탐색은 프로토타입의 `OrbitCameraComponent` 및 공용 `Game/Content/BabyDoll/Config/Prototype.json` 설정을 사용합니다. 기본 거리 430cm, 달릴 때 560cm, 화각 80→96도, 시선 회전·추적 응답, 벽 앞 즉시 당김과 부드러운 거리 복귀를 기존 코드로 처리합니다. 실제 이동 속도를 전달하므로 달리기 카메라 변화도 동작합니다. 평소 WASD는 기존 200cm/s 자유 이동이며 Shift는 프로토타입의 최대 속도 설정을 사용합니다. 플레이어의 실제 높이·반경·눈높이는 레벨의 `LevelWalkBodyComponent`를 따릅니다.

현재 곰돌이의 시각 루트에는 `VoxelDollComponent`와 Body/Head/LeftArm/RightArm/LeftLeg/RightLeg의 Transform 참조가 저장됩니다. 기존 외형을 새로 생성하지 않고 프로토타입의 대기 호흡, 걷기·달리기 팔다리 동작, 몸 흔들림·기울기, 시선에 따른 머리 회전을 연결합니다. 실제 이동 거리로 보행 주기를 진행하므로 벽에 막혔을 때 제자리 걷기를 하지 않습니다. Pause는 동작을 멈추며 Stop은 편집용 자세를 유지합니다. 처음 레벨을 열 때의 120cm 정규화 스케일과 작성된 로컬 자세를 보존합니다.

아트팀이 같은 여섯 파트의 메시·이름을 바꿔도 참조 ID를 유지하면 기본 동작이 계속 적용됩니다. 현재 Inspector의 컴포넌트 참조는 읽기 전용이므로 파트 오브젝트를 교체하려면 레벨 데이터에서 여섯 참조를 갱신해야 합니다. 구조가 다른 스키닝 캐릭터의 클립을 자동으로 연결하는 기능은 아닙니다. 파트가 없는 경우 이 기본 동작은 적용하지 않으며 이동용 충돌과 플레이어 조작은 유지됩니다. 별도의 애니메이션 파일은 추가하지 않았습니다.

`--lv01-editor-play-test`는 기존 리그의 걷기·달리기·머리 회전, 정지 시 보행 주기, 기준 스케일, Pause 및 자세 복원과 카메라 벽 당김·보간 복귀·달리기 거리/화각을 함께 확인합니다.

## Empty에서 조작 가능한 곰돌이 추가

최신 Game 빌드의 에디터에서 Play를 Stop하고 Hierarchy의 Create Empty로 오브젝트를 만듭니다. Inspector의 Add Component에서 `BabyDollCharacterComponent`를 추가하고 `Build prototype visual`을 한 번 체크합니다. 체크는 실행 버튼처럼 작동하여 즉시 해제됩니다. 120cm 곰돌이 외형, 기본 동작 참조, `LevelWalkBodyComponent`, 플레이 카메라가 자동으로 연결됩니다. 기존 플레이 컨트롤러가 있으면 새 곰돌이를 조작 대상으로 지정합니다. 이전 곰돌이는 자동 삭제하지 않습니다.

곰돌이 루트의 Position을 바닥 위로 배치합니다. 현재 LV01에서는 예를 들어 X=600, Y=0, Z=-1200(cm)을 사용할 수 있습니다. 원점은 이 맵의 바닥 밖입니다. 레벨을 저장하고 Play를 누른 뒤 `LV01 Play` 화면을 클릭하면 WASD와 마우스로 조작합니다. 빈 새 레벨에는 `LevelCollisionBoxComponent`의 Walkable Floor가 켜진 바닥도 필요합니다. 캐릭터 생성 기능은 바닥을 만들지 않습니다. Height와 Collision radius를 변경하면 외형과 이동용 보디 치수가 함께 갱신됩니다.

## Empty에서 스티치 추가와 벽 근접 시야

Stop 상태에서 Create Empty → Add Component → `BabyDollEnemyComponent` → `Build prototype visual`을 한 번 체크합니다. 300cm 스티치 외형과 지름 100cm/높이 300cm의 충돌 상자를 같은 루트에 생성합니다. `BoxColliderComponent`는 엔진 물리용, `LevelCollisionBoxComponent`는 레벨 탐색의 이동·카메라 충돌용입니다. 루트를 이동하거나 크기 필드를 변경하면 충돌도 따라갑니다. 반복 체크로 외형·충돌을 중복 생성하지 않습니다. 적 AI를 시작하는 기능은 아닙니다. 현재 전달용 LV01의 기존 스티치와 곰돌이에도 생성 컴포넌트 및 기존 외형 참조를 저장했습니다.

3인칭 카메라가 벽에 당겨져도 곰돌이 메시를 숨기지 않습니다. 근접 시에는 충돌로 계산된 카메라 위치를 유지한 채 몸 쪽으로 시선을 내리고 화각을 넓혀 곰돌이를 보여 줍니다. 사용자가 V로 선택하는 1인칭 모드에서는 몸을 숨깁니다. 에디터 Play와 독립 실행에 동일하게 적용합니다.
