#pragma once

#include "AssetManager.h"
#include "Audio/AudioSystem.h"
#include "Reflection/TypeRegistry.h"
#include "Core/Math/Vector2.h"
#include "DisplaySettings.h"
#include "ImGuiSystem.h"
#include "Physics/CollisionProfile.h"
#include "Physics/JoltRuntime.h"
#include "Renderer/PostProcessPasses.h"
#include "Renderer/SceneShadowAtlases.h"
#include "Renderer/WidgetRenderer.h"
#include "UI/GlyphCache.h"
#include "WindowsApplication.h"

#include "DataHub_Interface.h"

#include <memory>
#include <vector>

namespace Hakko
{
	class D3D12Renderer;
}

class IApplication;
class PanelSlot;
class Viewport;
class Widget;
class WorldContext;

/** 게임 컴포넌트 타입을 등록하는 함수다. 하나라도 실패하면 false를 반환한다. 게임 충돌 채널도 이 함수 안에서 정의한다. */
using ComponentTypeRegistration = bool (*)(TypeRegistry<Component>& registry);

/**
 * 창, 렌더러, AssetManager, TypeRegistry<Component>, JoltRuntime 및 AudioSystem을 소유하고 메인 스레드에서 공통 프레임 순서를 실행한다.
 */
class Engine
{
	// 생성과 소멸
public:
	/**
	 * registerGameComponentTypes는 Run이 엔진 컴포넌트 타입 등록 직후에 한 번 호출한다.
	 * 게임 타입이 없으면 nullptr을 넘긴다.
	 * initialWindowMode는 창이 처음 보일 때의 모드다. 적용에 실패하면 경고를 남기고 Windowed로 시작한다.
	 */
	explicit Engine(ComponentTypeRegistration registerGameComponentTypes = nullptr, WindowMode initialWindowMode = WindowMode::Windowed);
	~Engine();

	Engine(const Engine&) = delete;
	Engine& operator=(const Engine&) = delete;
	Engine(Engine&&) = delete;
	Engine& operator=(Engine&&) = delete;

	/**
	 * application을 호출 중에만 빌려 서비스 초기화, 프레임 실행 및 정리를 수행한다.
	 * Engine 인스턴스당 한 번 호출한다. 실패 반환은 정리 후 1로 처리한다.
	 * application이 GUI를 요구했는데 GUI 준비에 실패한 경우도 실패로 처리한다.
	 * 정상 종료에서는 창 메시지의 종료 코드를 반환한다. C++ 예외는 호출자에게 전파된다.
	 */
	int Run(IApplication& application);

	/**
	 * 창 모드를 바꾼다. WindowedFullscreen은 창이 있는 모니터 전체를 덮고, Windowed는 덮기 전의 위치, 크기, 최대화 상태로 되돌린 뒤 DisplaySettings의 창 모드 해상도가 있으면 적용한다.
	 * 앱의 전환이라 DisplaySettings의 창 적용 허용과 상관없이 바꾼다. 해상도 적용만 허용된 동안 한다. 지금과 같은 모드면 아무것도 하지 않는다. 지원하지 않는 모드이거나 바꾸기에 실패하면 false이며 지금 모드로 남는다. OnInitialize부터 OnShutdown까지 메인 스레드에서 호출한다.
	 */
	bool SetWindowMode(WindowMode mode);

	/** 지금 창 모드다. */
	WindowMode GetWindowMode() const;

	/**
	 * DisplaySettings의 값을 실제 창에 적용할지 정한다. 기본은 허용하지 않으며, 그동안 게임 코드가 정한 값은 저장만 된다.
	 * 창을 게임 화면으로 쓰는 앱만 허용한다. 에디터처럼 창이 게임 화면이 아닌 앱은 허용하지 않는다. OnInitialize부터 OnShutdown까지 메인 스레드에서 호출한다.
	 */
	void SetDisplaySettingsAllowed(bool allowed) { displaySettings.SetAllowed(allowed); }

	/**
	 * 탐색기에서 끌어온 파일을 창이 받을지 정한다. 기본은 받지 않는다.
	 * 켜기에 실패하면 false를 반환하고 받지 않는 상태로 남는다. OnInitialize부터 OnShutdown까지 메인 스레드에서 호출한다.
	 */
	bool SetFileDropEnabled(bool enabled);

	/** 창 위로 끌고 있는 파일의 상태를 읽기 전용으로 빌려준다. OnInitialize부터 OnShutdown까지 유효하다. */
	const FileDragState& GetFileDragState() const;

	/**
	 * 지금 커서 위치에 파일을 놓아도 되는지 알린다. 엔진이 프레임마다 false로 되돌리므로 받을 프레임마다 OnGui에서 다시 호출한다.
	 */
	void SetFileDropAccepted(bool accepted);

	/**
	 * 프레임 루프 종료를 요청한다. 거절되지 않으며, 루프가 다음 프레임을 시작하기 전에 끝내고 정상 종료 코드 0으로 정리한다.
	 * 메인 스레드에서 OnInitialize부터 OnShutdown까지 호출할 수 있다.
	 */
	void RequestExit() { exitRequested = true; }

	/** 엔진이 소유한 오디오 시스템을 빌려준다. OnInitialize부터 OnShutdown까지 메인 스레드에서 사용한다. */
	AudioSystem& GetAudioSystem() { return audioSystem; }

	/** 빈 WorldContext를 만들어 빌려준다. 주소는 DestroyWorldContext까지 유지된다. OnInitialize부터 OnShutdown까지 메인 스레드에서 사용한다. */
	WorldContext& CreateWorldContext();

	/** context와 그 안의 World를 파괴한다. context는 이 Engine이 만든 것이어야 한다. */
	void DestroyWorldContext(WorldContext& context);

	/** viewport의 소유권을 받아 프레임마다 그린다. 반환 참조는 Shutdown까지 유효하다. OnInitialize부터 OnShutdown까지 메인 스레드에서 사용한다. */
	Viewport& AddViewport(std::unique_ptr<Viewport> viewport);

private:
	/**
	 * 엔진과 게임 컴포넌트 타입, Jolt, 창 및 오디오를 초기화한 뒤 (enableGui면 ImGui), DataHub와 렌더러를 준비하고 방향광 섀도 맵을 등록한다.
	 * 창이 메인 스레드의 COM 방식을 정하므로 오디오보다 먼저 초기화한다.
	 * 오디오 초기화에 실패하면 경고를 남기고 소리 없이 계속한다.
	 * enableGui면 렌더러가 ImGui 출력 백엔드를 등록했는지까지 확인한다.
	 */
	bool Initialize(bool enableGui);
	int RunFrameLoop(IApplication& application);
	/**
	 * 칸마다 창 입력을 UI에 먼저 주고 남은 입력을 건넨 뒤, 처음이면 오디오를 연결해 플레이를 시작하고 한 프레임을 갱신한다.
	 * 멈춘 칸의 World는 소리를 멈춘다. clientSize는 창 클라이언트 픽셀 크기이며 최소화 중에는 0이다.
	 */
	void UpdateWorldContexts(float deltaSeconds, const Vector2& clientSize);
	/** 모든 칸의 World에 플레이 끝을 알린다. 앱이 정리되기 전에 호출한다. */
	void EndPlayWorldContexts();
	/** 뷰포트에 차례로 물어 처음 정한 커서 상태를, 아무도 정하지 않으면 Visible을 창에 적용한다. OnGui 뒤에 호출한다. */
	void ApplyCursorMode();
	bool Shutdown();

private:
	// Shutdown에서 렌더러를 먼저 해제한다. 멤버 자동 소멸에서도 창 객체가 가장 오래 살아 있도록 둔다.
	WindowsApplication windowsApplication;

	// 게임 코드가 원하는 화면 출력 설정이다. 창을 참조하므로 windowsApplication 뒤에 선언해 먼저 소멸한다.
	DisplaySettings displaySettings{ windowsApplication };

	// 렌더러가 Init부터 Finalize까지 ImGui Context를 사용하므로 렌더러보다 먼저 선언해 나중에 소멸한다.
	ImGuiSystem imguiSystem;

	AssetManager assetManager;

	// 게임 UI 글리프 아틀라스다. 렌더러와 무관한 CPU 자원이라 소멸 순서 제약이 없다.
	GlyphCache glyphCache;

	// 게임 등록 함수가 채널을 정의하므로 등록 전에 만들어져 있어야 한다.
	CollisionProfile collisionProfile;

	// 창, ImGui와 렌더러에 의존하지 않으므로 기존 소멸 순서 제약과 무관하다.
	TypeRegistry<Component> componentTypeRegistry;
	// 위젯과 슬롯의 타입 이름, 생성 및 필드다. 컴포넌트 등록부와 같은 규칙을 따른다.
	TypeRegistry<Widget> widgetTypeRegistry;
	TypeRegistry<PanelSlot> panelSlotTypeRegistry;

	// 비소유 함수 포인터. nullptr이면 게임 타입 등록을 건너뛴다.
	ComponentTypeRegistration registerGameComponentTypes = nullptr;
	// 생성자에서 받아 Initialize가 창을 만들 때 넘긴다.
	WindowMode initialWindowMode = WindowMode::Windowed;

	JoltRuntime joltRuntime;

	// 장치를 열지 못해도 엔진은 계속 실행하므로 초기화 상태와 무관하게 Shutdown을 호출할 수 있다.
	AudioSystem audioSystem;

	// 앱이 요청해 만든 World 칸이다. 칸 주소가 바뀌지 않도록 unique_ptr로 둔다. Shutdown에서 렌더러 정리 전에 비운다.
	std::vector<std::unique_ptr<WorldContext>> worldContexts;

	// 앱이 넘긴 뷰포트다. 칸을 가리키므로 Shutdown에서 칸보다 먼저 비운다.
	std::vector<std::unique_ptr<Viewport>> viewports;

	// 초기화에 성공한 렌더러만 소유한다. nullptr이면 Finalize할 렌더러가 없다.
	std::unique_ptr<Hakko::D3D12Renderer> renderer;

	// DataHub가 소유하는 그림자 깊이 텍스처다. 창 크기와 무관하게 모든 장면이 재사용한다.
	SceneShadowAtlases shadowAtlases;

	// 레이어 후처리 칸을 매 프레임 설정한다. 다룰 DataHub 자원은 DataHub 종료에서 정리되므로 소멸 순서 제약이 없다.
	PostProcessPasses postProcessPasses;

	// 위젯 그리기 요소를 렌더러에 보낸다. DataBox는 DataHub 종료에서 정리되므로 소멸 순서 제약이 없다.
	WidgetRenderer widgetRenderer;

	// 초기화 또는 OnResize에 마지막으로 전달한 클라이언트 영역의 픽셀 크기다.
	int renderWidth = 0;
	int renderHeight = 0;

	// Init이 실패하거나 예외를 던져도 부분적으로 채워진 DataHub를 정리한다.
	bool shouldFinalizeDataHub = false;
	bool hasRun = false;
	// RequestExit가 설정한다. 프레임 루프가 프레임마다 처음에 확인한다.
	bool exitRequested = false;
};
