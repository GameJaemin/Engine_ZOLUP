# 빌드 및 개발 환경

## 필요한 도구

| 항목 | 설치 요건 |
| --- | --- |
| 대상 플랫폼 | Windows x64 |
| IDE | Visual Studio 2022 17.14 이상 또는 Visual Studio 2026 |
| 워크로드 | C++를 사용한 데스크톱 개발 |
| C++ 도구 집합 | VS 2022는 MSVC v143, VS 2026은 MSVC v145 |
| Windows SDK | Windows 10/11 SDK |

Visual Studio Installer에서 워크로드와 해당 구성 요소를 설치합니다. VS 2022의 최소 버전은 현재 솔루션 형식인 `.slnx`의 [정식 지원 기준](https://devblogs.microsoft.com/dotnet/introducing-slnx-support-dotnet-cli/)에 따른 것입니다.

## 빌드 방법

1. Visual Studio에서 저장소 루트의 `SeonEngine.slnx`를 엽니다.
2. 구성을 `Debug` 또는 `Release`, 플랫폼을 `x64`로 선택합니다. 에디터 없는 게임 배포 빌드는 `ReleaseGame`을 선택합니다(아래 "게임 배포 구성").
3. **빌드 -> 솔루션 빌드**를 실행합니다.

## Visual Studio에서 실행

Debug 및 Release x64에서 로컬 Windows 디버거로 F5를 누르면 기본 인자 `--editor`로 범용 에디터가 열립니다. 다른 모드로 실행하려면 **프로젝트 속성 > 구성 속성 > 디버깅 > 명령 인수**에서 현재 구성의 인자를 원하는 값으로 바꿉니다. 예를 들어 `--third-person`을 입력하면 Map_Prototype에서 곰 인형 Doll 3인칭 데모가 열립니다.

개인 인자는 Git에서 제외되는 `SeonEngine.vcxproj.user`에 구성별로 저장됩니다. 공유 기본값으로 돌아가려면 Visual Studio를 닫고 이 파일에서 해당 구성의 `LocalDebuggerCommandArguments` 항목을 제거합니다.

## 소스와 헤더 경로

프로세스 진입점은 `Game/Source/GameMain.cpp`에 둡니다. 인자 없이 실행하면 게임이 타이틀에서 전체 화면으로 시작하며 `--windowed`로 창 모드로 시작합니다. `--editor` 또는 `--asset-editor`를 지정하면 최신 에디터가 열립니다. `ReleaseGame`에서는 이 두 인자를 무시하고 게임을 시작합니다. Content Browser에서 `Game/Content/Maps/Map_Prototype.level.json`을 열고 툴바의 Play로 v4 프로토타입을 실행합니다. 구형 `--contents` 장면과 전용 편집기·변환 명령은 제거했습니다. [맵 편집과 실행](MapPrototype.md)을 참고합니다. 하나의 실행 프로젝트에서 `Engine/Source`, `Game/Source` 및 `Editor/Source`의 소스를 함께 빌드합니다.

Debug, Release의 추가 포함 디렉터리에 `$(ProjectDir)Engine\Source`와 `$(ProjectDir)Editor\Source`를 지정합니다. `ReleaseGame`에는 `Editor\Source`가 없습니다. 엔진 공용 수학 코드는 `Engine/Source/Core/Math`에 두고, 다른 폴더에서 사용할 때는 `#include "Core/Math/Vector3.h"`처럼 소스 루트 기준 경로로 포함합니다.

## 게임 배포 구성

`ReleaseGame`은 Release와 같은 최적화 설정으로 에디터를 빼고 빌드하는 게임 배포 구성입니다. 배포 패키지(`Tools/AssetPipeline/PackageBabyDoll.ps1`, `UpdateBabyDoll.ps1`)는 이 구성의 출력을 씁니다.

- 전처리 정의 `SE_WITH_EDITOR`는 Debug, Release에서 `1`, `ReleaseGame`에서 `0`입니다. 에디터 실행 경로(`GameMain.cpp`, `GameLaunch.h`, `GameLaunchApplications.cpp`)는 `#if SE_WITH_EDITOR`로 감쌉니다. `GameLaunch.h`는 정의가 없으면 컴파일 오류를 냅니다.
- `ReleaseGame`은 `Editor/Source`의 모든 cpp와 게임의 에디터 전용 소스(`Game/Source/GameEditorRegistration.cpp`, `Game/Source/BabyDoll/InteractionVolumeVisualizer.cpp`)를 빌드하지 않습니다. 목록은 `SeonEngine.vcxproj` 맨 끝의 `ExcludedFromBuild` 항목입니다.
- 게임 쪽에 에디터 헤더를 쓰는 소스를 새로 만들면 위 제외 목록에 추가합니다. 빠뜨리면 `ReleaseGame` 빌드에서 에디터 헤더를 찾지 못해 컴파일 오류가 납니다. Debug, Release에서는 드러나지 않으므로 에디터 관련 게임 코드를 바꾼 뒤에는 `ReleaseGame`도 빌드합니다.
- vcpkg는 구성 이름이 `Release`로 시작하는지로 Release 라이브러리를 고릅니다. 새 배포 구성을 만들 때도 이름을 `Release`로 시작하게 합니다.
- 게임은 실행 파일 기준 루트의 `DerivedDataCache/Textures/v1`에서 재질 텍스처 캐시를 읽습니다. 배포할 때는 이 폴더를 같은 상대 위치에 넣습니다. 캐시가 없는 텍스처는 PNG로 읽혀 맵 열기가 느려집니다. 캐시는 에디터의 `도구 > 텍스처 캐시 빌드`로 만들며, 그 실행에서 연 맵의 텍스처만 빌드합니다.

## 외부 라이브러리

외부 라이브러리 파일을 직접 추가할 때는 `Engine/ThirdParty/<라이브러리>/`에 둡니다. 가져온 파일은 수정하지 않으며, 각 라이브러리 폴더의 README에 출처와 버전을 기록합니다.

| 라이브러리 | 용도 | 버전 | 추가 포함 디렉터리 |
| --- | --- | --- | --- |
| RapidJSON | JSON 읽기 | 커밋 `24b5e7a8` ([README](../Engine/ThirdParty/RapidJSON/README.md)) | `$(ProjectDir)Engine\ThirdParty\RapidJSON\include` |

헤더 전용 라이브러리이므로 링크 설정은 없습니다. 소스에서는 `#include "rapidjson/document.h"`처럼 포함합니다.

### vcpkg 패키지

[vcpkg 매니페스트](../Engine/ThirdParty/vcpkg.json)는 프로젝트에서 사용할 패키지와 버전 기준(`builtin-baseline`)을 선언합니다. Visual Studio Installer에서 `vcpkg 패키지 관리자` 구성 요소를 설치합니다. MSBuild는 [Directory.Build.targets](../Directory.Build.targets)에서 현재 Visual Studio의 vcpkg를 불러오고, 패키지 빌드에도 같은 Visual Studio를 지정합니다. 설치 위치는 `Intermediate/vcpkg_installed/<도구 집합>/x64-windows-static-md/`입니다.

| 패키지 | 용도 |
| --- | --- |
| `directx-headers` | Direct3D 12 API 헤더와 `d3dx12.h` 보조 타입 |
| `directx-dxc` | 렌더러 초기화 시 기본 HLSL 셰이더 컴파일 |
| `directxtex` | 텍스처 캐시 빌드의 밉 생성, BC7 압축 및 DDS 읽기와 쓰기 |
| `imgui` | 에디터 UI에 사용할 Dear ImGui. `docking-experimental`, `win32-binding`, `dx12-binding` 기능을 설치 |
| `imguizmo` | 에디터 뷰포트의 3D Transform 기즈모 |
| `joltphysics` | 충돌 검사와 물리 시뮬레이션용 정적 라이브러리 |
| `miniaudio` | 오디오 출력 장치와 소리 파일 재생. 헤더만 설치됨 |
| `freetype` | 게임 UI 글자를 비트맵으로 만드는 폰트 라이브러리. 기본 기능(brotli, bzip2, png, zlib)은 끄고 `error-strings`만 설치 |

MSBuild는 Jolt 헤더를 사용하는 `JoltRuntime.cpp`, `JoltObjectLayers.cpp`, `JoltBroadPhaseLayers.cpp` 및 `JoltPhysicsScene.cpp`에 `JPH_OBJECT_STREAM`과 `JPH_FLOATING_POINT_EXCEPTIONS_ENABLED`를 지정합니다. 이 정의는 설치된 패키지의 `share/Jolt/JoltConfig.cmake`에 있는 공개 컴파일 정의를 따릅니다.

miniaudio 패키지는 `.lib` 없이 `miniaudio.h`만 설치합니다. 함수 구현은 [MiniaudioImplementation.cpp](../Engine/Source/Audio/MiniaudioImplementation.cpp)에서 `MINIAUDIO_IMPLEMENTATION`을 정의한 뒤 헤더를 포함해 한 번만 컴파일합니다. 다른 파일에서는 이 매크로 없이 헤더만 포함합니다. Windows 오디오 DLL은 실행 중에 불러오므로 추가 링크 설정은 없습니다.

[`vcpkg-configuration.json`](../Engine/ThirdParty/vcpkg-configuration.json)은 저장소의 ImGuizmo 오버레이 포트를 등록합니다. [오버레이 포트](../Engine/ThirdParty/vcpkg-overlays/imguizmo/portfile.cmake)는 원본 ImGuizmo 1.10에 [회전 링 패치](../Engine/ThirdParty/vcpkg-overlays/imguizmo/rotation-rings.patch)를 적용한 뒤 빌드합니다.

### Windows 시스템 라이브러리

`SeonEngine.vcxproj`의 링크 입력에 `ole32.lib`와 `windowscodecs.lib`를 지정합니다. 이미지 로더의 COM 초기화와 정리 호출은 `ole32.lib`, WIC 팩토리 식별자는 `windowscodecs.lib`를 사용합니다.

### 렌더러 소스

`Engine/Renderer/`는 [Hakko 커밋 `78e6eb6`](https://github.com/blumous/Hakko/tree/78e6eb6349932ff6d4654f153538b2a9ee49387e)의 `Hakko/Data/`, `Hakko/Core/`, `Hakko/Render/`에서 가져온 소스, 헤더, 기본 셰이더를 담습니다. 갱신할 때는 원본의 파일 배치를 유지하고 `SeonEngine.vcxproj`와 `.filters`의 목록을 함께 확인합니다. 파일 읽기용 `DataHub_FileLoader`와 `DataHub_Interface`는 반입 범위에서 제외합니다. `.vcxproj`에서 C++ 소스를 직접 컴파일하고, 셰이더는 프로젝트에서 소스 파일로 표시합니다.

SeonEngine에서는 `D3D12Renderer`를 직접 사용할 수 있도록 어댑터와 팩토리를 제거하고, `RenderLimits`와 `RenderTuning`을 `D3D12Renderer.h`에 둡니다. 원본을 갱신할 때 이 변경을 함께 확인합니다.

`SeonEngine.vcxproj`는 빌드 시 같은 구성의 vcpkg 패키지에서 `dxcompiler.dll`과 `dxil.dll`을 실행 파일 옆에 복사합니다. 기본 셰이더는 하위 폴더 구조를 유지해 `Render/D3D12/shader/`에 복사합니다.

## 도구 집합 선택과 출력 경로

MSBuild가 자동으로 읽는 [Directory.Build.props](../Directory.Build.props)에서 `VisualStudioVersion`에 따라 `SEPlatformToolset`을 선택합니다. [SeonEngine.vcxproj](../SeonEngine.vcxproj)의 Debug, Release는 `PlatformToolset`에 `$(SEPlatformToolset)`을 사용합니다. [MSBuild 공통 설정 안내](https://learn.microsoft.com/en-us/visualstudio/msbuild/customize-by-directory)

| 빌드 환경 | VisualStudioVersion | 도구 집합 |
| --- | --- | --- |
| VS 2022 | `17.0` | `v143` |
| VS 2026 | `18.0` | `v145` |

저장소 루트를 기준으로 출력, 중간 파일을 도구 집합별로 분리합니다.

| 속성 | 경로 |
| --- | --- |
| `OutDir` | `Binaries/<도구 집합>/<플랫폼>/<구성>/` |
| `IntDir` | `Intermediate/<도구 집합>/<프로젝트 이름>/<플랫폼>/<구성>/` |

두 폴더는 빌드 결과물이므로 `.gitignore`로 버전 관리에서 제외합니다.

## 자산 폴더

게임 자산은 `Game/Content/`, 엔진 기본 자산은 `Engine/Content/`에 둡니다. 코드에서는 `Game/Content/Meshes/Box.gltf`처럼 저장소 루트 기준 상대 경로로 가리키며, `Engine/Source/Paths.h`의 `Paths::GetAbsolutePath`가 이를 절대 경로로 바꿉니다.

경로 표기, 자산 조회 키 및 실패 로그는 [자산 경로 규칙](Conventions/PathConvention.md)을 따릅니다.

자산은 출력 폴더로 복사하지 않습니다. `Paths::GetRootDirectory`는 실행 파일이 위 `OutDir` 배치(`Binaries` 아래 세 단계)에 있다는 전제로 저장소 루트를 구하므로, 실행 파일만 다른 위치로 옮기면 자산을 찾지 못합니다. `OutDir`의 깊이를 바꾸면 이 함수도 함께 고칩니다.

## 소스 인코딩과 편집기 설정

저장소 루트의 [.editorconfig](../.editorconfig)는 UTF-8(BOM 없음), CRLF와 파일 끝 줄바꿈을 지정합니다. C++ 헤더와 소스는 탭으로 들여쓰고 탭 표시 폭은 4칸입니다. 이 파일을 지원하는 편집기를 사용합니다. 기존 파일의 인코딩은 자동으로 일괄 변환되지 않으므로 CP949 파일을 가져올 때는 원래 인코딩으로 읽은 뒤 UTF-8로 변환합니다.

[Directory.Build.props](../Directory.Build.props)의 공통 C++ 컴파일 옵션 `/utf-8`은 Debug와 Release의 소스 및 실행 문자 집합을 UTF-8로 지정합니다. 프로젝트의 `CharacterSet=Unicode`는 Windows API의 문자 형식 선택에 사용되며 소스 파일 인코딩 설정과 별개입니다. Win32의 `W` 계열 API에 전달하는 wide 문자열은 계속 UTF-16을 사용합니다.

같은 위치의 `/bigobj`는 obj 파일이 담을 수 있는 섹션 수 한도(기본 65,279개)를 늘립니다. 템플릿 인스턴스가 많은 소스가 이 한도를 넘으면 C1128 오류가 나기 때문에 공통으로 켭니다.

## C++ 병렬 컴파일

`Debug|x64`는 MSVC의 `/MP` 옵션으로 여러 C++ 소스 파일을 병렬 컴파일합니다. 이 설정은 `SeonEngine.vcxproj`의 `MultiProcessorCompilation`에서 지정합니다.

### Game 증분 빌드 구조

`GameMain.cpp`에는 명령행 해석과 실행 선택만 둡니다. 구체 Application과 헤더에 구현된 기존 테스트·도구는 `GameLaunch*.cpp`에서 실행하고, 컴포넌트 등록은 `GameComponentRegistration.cpp`에서 처리합니다. 실행 함수의 공용 선언은 `GameLaunch.h`, 온라인 실행 옵션의 데이터 타입은 `BabyDollOnlineLaunch.h`에 둡니다. 콘텐츠 테스트 헤더만 수정했을 때 진입점을 다시 컴파일하지 않도록 하는 경계입니다.

콘텐츠 작성 도구와 대형 테스트의 함수 본문은 같은 이름의 cpp에 둡니다. 예를 들어 `ContentAuthoring.cpp`, `HidingAuthoring.cpp`, `TriggerAuthoring.cpp`, `ContentKitTests.cpp`, `LevelScenarioTests.cpp`를 수정하면 그 구현을 사용하는 실행 cpp까지 다시 컴파일할 필요가 없습니다. 공용 헤더의 타입·선언을 바꾸면 관련 cpp의 재컴파일은 여전히 필요합니다.

시나리오 상태·직렬화는 `LevelScenario.cpp`, 게임 진행 어댑터는 `LevelScenarioRuntime.cpp`, 표시와 안내는 `LevelScenarioUi.cpp`, `LevelScenarioGuide.cpp`, `LevelScenarioPresentation.cpp`에서 각각 컴파일합니다. cpp를 다른 cpp나 헤더에 include하지 않습니다. 템플릿과 짧은 접근자를 제외한 새 구현도 이 구조를 따릅니다. [Game 콘텐츠 코드 작성 규칙](../Game/AGENTS.md)을 참고합니다.

Release는 `/GL` 및 LTCG 최적화를 사용합니다. C++ 컴파일 단위를 분리해도 링크 최적화 시간은 남으므로, 전체 빌드와 증분 빌드 시간을 따로 비교합니다.

`PrototypeMapComponent.cpp`는 Play 실행을, `PrototypeMapRegistration.cpp`는 타입·속성 등록을 담당합니다. `ContentFieldViews.cpp`는 콘텐츠 타입별 속성 표시를 값 타입별로 한 번씩 컴파일합니다. 새 필드는 기존 `ContentFieldViews::Expose`로 등록하고, 새로운 값 타입을 도입할 때만 `ContentFieldViews.h`의 지원 타입 검사와 cpp의 명시적 인스턴스를 함께 추가합니다. 필드 이름, 표시 프로필과 저장·검증 규칙은 이 경계에서도 유지합니다.

프로젝트는 `PreferredToolArchitecture=x64`로 64비트 MSVC 도구를 사용합니다. 32비트 도구에서 큰 최적화 단위 때문에 증분 LTCG를 포기하는 제한을 피하기 위한 설정이며, 대상 플랫폼과 Release 최적화 수준은 유지합니다.

## 설정 확인

확인할 VS 버전의 **Developer PowerShell** 또는 **Developer Command Prompt**를 열고, 저장소 루트에서 실행합니다.

```powershell
msbuild SeonEngine.vcxproj /nologo /p:Configuration=Debug /p:Platform=x64 /getProperty:VisualStudioVersion,SEPlatformToolset,PlatformToolset,OutDir,IntDir
```

`PlatformToolset`이 VS 2022에서는 `v143`, VS 2026에서는 `v145`이고 출력 경로에도 같은 도구 집합이 포함되는지 확인합니다. `Configuration=Release`로 바꾸면 Release 설정을 조회합니다. 이 명령은 설정만 조회하며 컴파일, 실행하지 않습니다.
