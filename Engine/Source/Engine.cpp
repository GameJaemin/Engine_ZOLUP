#include "Engine.h"

#include "AssetManager.h"
#include "Core/FrameTimer.h"
#include "Core/Log.h"
#include "Core/Math/Vector2.h"
#include "Component/EngineComponentTypes.h"
#include "IApplication.h"
#include "Renderer/FurRendering.h"
#include "Renderer/ParticleRendering.h"
#include "Renderer/PostProcessPasses.h"
#include "Renderer/PreComputeSlotAllocator.h"
#include "Renderer/RenderScene.h"
#include "Renderer/SceneRenderRequest.h"
#include "Renderer/TextureRenderTarget2D.h"
#include "Renderer/ViewportRect.h"
#include "UI/EngineWidgetTypes.h"
#include "UI/UIScale.h"
#include "Viewport.h"
#include "World.h"
#include "WorldContext.h"

#include "D3D12Renderer.h"
#include "DataHub.h"
#include "DataHub_Interface.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace
{
	// 에디터와 게임이 함께 쓰는 ImGui 기본 글꼴이다. ImGui 내장 글꼴에는 한글이 없다.
	constexpr const char* DefaultGuiFontPath = "Engine/Content/Fonts/NotoSansCJKkr-Regular.otf";

	// 후처리 슬롯 0에 톤매핑을 설정한다. saturation은 0이면 흑백, 1이면 기본 채도다.
	void ConfigureTonemap(std::uint8_t layer, Hakko::DataHub::Tonemap_Mode mode, float saturation)
	{
		Hakko::DataHub::RTB_SetTonemap tonemap{};
		tonemap.ppSlot = 0;
		tonemap.mode = mode;
		tonemap.saturation = saturation;
		Hakko::DataHub::SendRTB(tonemap, layer);
	}

	// 요청의 뷰 모드에 맞춰 톤맵과 사용자 후처리를 설정한다.
	// 언릿은 톤맵 곡선과 색 보정 없이 0~1로 자르기만 하고 사용자 후처리를 건너뛴다. FXAA(슬롯 1)는 그대로 둔다.
	void ConfigureViewPostProcess(std::uint8_t layer, const SceneView& view)
	{
		if (view.viewMode == SceneViewMode::Unlit)
		{
			ConfigureTonemap(layer, Hakko::DataHub::Tonemap_Mode_None, 1.0f);
			PostProcessPasses::Configure(layer, {});
			return;
		}

		ConfigureTonemap(layer, Hakko::DataHub::Tonemap_Mode_ACES, view.saturation);
		PostProcessPasses::Configure(layer, view.postProcessPasses);
	}

	// 후처리 설정은 레이어마다 따로 저장되므로 새로 만든 레이어에도 같은 설정을 보낸다.
	void ConfigureDefaultRenderPasses(std::uint8_t layer)
	{
		// 털 셸이 그리기 데이터 칸에서 털 값을 읽도록 칸 타입을 정한다. 털을 그리지 않는 요청은 이 칸이 비어 있다.
		FurRendering::ConfigureLayer(layer);

		// 포워드 SSAO가 읽을 불투명 깊이를 먼저 만든다.
		Hakko::DataHub::SetLayerEarlyZ(true, layer);

		// 반경 25 cm, 깊이 바이어스 1 cm를 초깃값으로 사용한다.
		Hakko::DataHub::RTB_SetSSAO ambientOcclusion{};
		ambientOcclusion.radiusScale = 50.0f;
		ambientOcclusion.intensity = 0.7f;
		ambientOcclusion.biasScale = 40.0f;
		Hakko::DataHub::SendRTB(ambientOcclusion, layer);

		// 기준 픽셀과 카메라 공간 깊이 차이가 4 cm 미만인 샘플을 평균에 포함한다.
		Hakko::DataHub::RTB_SetAOBlur ambientOcclusionBlur{};
		ambientOcclusionBlur.depthThresholdScale = 16.0f;
		Hakko::DataHub::SendRTB(ambientOcclusionBlur, layer);

		// 슬롯 순서에 따라 톤매핑 결과에 FXAA를 적용한다.
		ConfigureTonemap(layer, Hakko::DataHub::Tonemap_Mode_ACES, 1.0f);

		Hakko::DataHub::RTB_SetFXAA antialiasing{};
		antialiasing.ppSlot = 1;
		Hakko::DataHub::SendRTB(antialiasing, layer);
	}

	// 레이어 0은 메인 화면이라 항상 유지한다. 새로 생긴 레이어에는 0번과 같은 기본 패스를 설정한다.
	void ResizeRenderLayers(std::size_t layerCount)
	{
		const std::size_t oldCount = Hakko::DataHub::LayerList.size();
		Hakko::DataHub::LayerList.resize(layerCount);
		for (std::size_t layer = oldCount; layer < layerCount; ++layer)
		{
			ConfigureDefaultRenderPasses(static_cast<std::uint8_t>(layer));
		}
	}

	FramePreparationResult PrepareRenderRequest(const SceneRenderRequest& request, const ViewportRect& renderArea, const SceneShadowAtlases& shadowAtlases, std::uint8_t layer, float elapsedSeconds)
	{
		float projectionAspectRatio = renderArea.width / renderArea.height;
		Hakko::DataHub::ViewTarget output{};

		if (request.target != nullptr)
		{
			const TextureRenderTarget2D& target = *request.target;
			const std::uint32_t outputWidth = target.GetWidth();
			const std::uint32_t outputHeight = target.GetHeight();
			const bool hasValidSize = outputWidth > 0 && outputHeight > 0;
			const bool isRegistered = !target.GetName().empty() && target.FindTextureID() != 0;

			if (!hasValidSize || !isRegistered)
			{
				Log::Write(LogLevel::Error, "Engine", "Invalid scene render target");
				return FramePreparationResult::Failed;
			}

			projectionAspectRatio = static_cast<float>(outputWidth) / static_cast<float>(outputHeight);
			output = Hakko::DataHub::ViewTarget{ target.GetName(), outputWidth, outputHeight };
		}

		RenderScene& scene = request.scene.get();
		const FramePreparationResult result = scene.PrepareFrame(request.view, renderArea, projectionAspectRatio, shadowAtlases, layer);
		if (result == FramePreparationResult::Ready)
		{
			Hakko::DataHub::SetLayerCompositeTarget(output, layer);

			// 셰이더의 g_Time은 레이어마다 따로 있어 준비한 레이어마다 보낸다.
			Hakko::DataHub::RTB_SetTime time{};
			time.totalTime = elapsedSeconds;
			Hakko::DataHub::SendRTB(time, layer);

			// 요청마다 뷰 모드, 채도와 후처리 목록이 다를 수 있어 매 프레임 그 요청이 쓰는 레이어에 보낸다.
			ConfigureViewPostProcess(layer, request.view);
		}

		return result;
	}

	// 뷰포트 하나가 이번 프레임에 그릴 장면 요청을 만든다. 보여 줄 World가 없거나 뷰포트가 그리지 않겠다고 하면 비어 있다.
	std::optional<SceneRenderRequest> BuildSceneRenderRequest(Viewport& viewport)
	{
		WorldContext* context = viewport.GetWorldContext();
		World* world = context != nullptr ? context->GetWorld() : nullptr;
		if (world == nullptr) { return std::nullopt; }

		SceneView view;
		if (!viewport.BuildSceneView(view)) { return std::nullopt; }

		return SceneRenderRequest{ world->GetRenderScene(), viewport.GetRenderTarget(), std::move(view) };
	}

	// 뷰포트가 그려지는 출력 대상의 픽셀 크기다. 출력 대상이 없으면 창 크기(clientSize)다.
	Vector2 GetViewportOutputSize(const Viewport& viewport, const Vector2& clientSize)
	{
		if (const TextureRenderTarget2D* target = viewport.GetRenderTarget())
		{
			return Vector2{ static_cast<float>(target->GetWidth()), static_cast<float>(target->GetHeight()) };
		}
		return clientSize;
	}

	// 뷰포트 출력 대상 전체를 덮는 UI 루트다. 절대 좌표는 출력 대상의 왼쪽 위가 (0, 0)이다.
	Geometry MakeViewportRootGeometry(const Vector2& outputSize)
	{
		return MakeRootGeometry(Vector2{ 0.0f, 0.0f }, outputSize, ComputeUIScale(outputSize, UIDesignSize));
	}

	// 뷰포트가 보여 주는 World의 위젯 층을 출력 대상 크기(outputSize)에 맞춰 배치한다.
	void LayoutViewportWidgets(Viewport& viewport, const Vector2& outputSize)
	{
		WorldContext* context = viewport.GetWorldContext();
		World* world = context != nullptr ? context->GetWorld() : nullptr;
		if (world == nullptr) { return; }

		world->GetWidgetLayer().Layout(MakeViewportRootGeometry(outputSize));
	}

	// 뷰포트가 보여 주는 World의 WidgetComponent 위젯을 camera로 투영해 배치하고 drawList 뒤에 넣는다. HUD보다 먼저 불러 아래에 그린다.
	void LayoutAndPaintWorldWidgets(Viewport& viewport, const Vector2& outputSize, const CameraViewInfo& camera, WidgetDrawList& drawList)
	{
		WorldContext* context = viewport.GetWorldContext();
		World* world = context != nullptr ? context->GetWorld() : nullptr;
		if (world == nullptr) { return; }

		WorldWidgetScreenLayer& layer = world->GetWorldWidgetScreenLayer();
		layer.Layout(MakeViewportRootGeometry(outputSize), camera);
		layer.Paint(drawList);
	}

	// 뷰포트가 보여 주는 World의 위젯 층이 그릴 요소를 drawList 뒤에 넣는다. LayoutViewportWidgets 뒤에 호출한다.
	void PaintViewportWidgets(Viewport& viewport, WidgetDrawList& drawList)
	{
		WorldContext* context = viewport.GetWorldContext();
		World* world = context != nullptr ? context->GetWorld() : nullptr;
		if (world == nullptr) { return; }

		world->GetWidgetLayer().Paint(drawList);
	}

	// 뷰포트가 보여 주는 World의 위젯 층에 마우스 버튼 입력을 먼저 주고, 위젯이 가져간 입력을 gameInput에서 뺀다.
	// 같은 World를 크기가 다른 뷰포트가 보여도 맞게 판정하도록, 입력을 준 뷰포트 크기로 다시 배치한 뒤 판정한다.
	void RouteWidgetInput(Viewport& viewport, World& world, const Vector2& clientSize, InputState& gameInput)
	{
		const Vector2 outputSize = GetViewportOutputSize(viewport, clientSize);
		// 최소화되어 창 크기가 0이면 배치할 수 없다. 이때는 클릭도 없다.
		if (outputSize.x <= 0.0f || outputSize.y <= 0.0f) { return; }

		LayoutViewportWidgets(viewport, outputSize);
		world.GetWidgetLayer().ProcessMouseInput(gameInput);
	}
}

// IApplication.h는 Engine을 전방 선언만 하므로 기본 구현은 Engine 정의를 아는 여기에 둔다.
void IApplication::OnCloseRequested(Engine& engine)
{
	engine.RequestExit();
}

Engine::Engine(ComponentTypeRegistration registerGameComponentTypes, WindowMode initialWindowMode)
	: registerGameComponentTypes(registerGameComponentTypes)
	, initialWindowMode(initialWindowMode)
{
}

Engine::~Engine()
{
	Shutdown();
}

int Engine::Run(IApplication& application)
{
	if (hasRun) { return 1; }
	hasRun = true;

	int exitCode = 1;

	// 렌더러가 Init에서 ImGui Context를 확인하므로 GUI 사용 여부를 앱 초기화보다 먼저 읽는다.
	const bool usesGui = application.UsesGui();
	if (Initialize(usesGui))
	{
		if (application.OnInitialize(*this))
		{
			exitCode = RunFrameLoop(application);
		}

		// 앱이 자기 객체를 정리하기 전에 플레이를 끝낸다. EndPlay가 앱의 객체를 쓸 수 있게 하기 위해서다.
		EndPlayWorldContexts();
		application.OnShutdown();
	}

	if (!Shutdown()) { return 1; }

	return exitCode;
}

bool Engine::SetWindowMode(WindowMode mode)
{
	// 해상도 적용 규칙을 한곳에 두려고 DisplaySettings에 맡긴다. 앱의 전환이라 창 적용 허용은 따지지 않는다.
	return displaySettings.ChangeWindowMode(mode);
}

WindowMode Engine::GetWindowMode() const
{
	return windowsApplication.GetWindowMode();
}

bool Engine::SetFileDropEnabled(bool enabled)
{
	return windowsApplication.SetFileDropEnabled(enabled);
}

const FileDragState& Engine::GetFileDragState() const
{
	return windowsApplication.GetFileDragState();
}

void Engine::SetFileDropAccepted(bool accepted)
{
	windowsApplication.SetFileDropAccepted(accepted);
}

WorldContext& Engine::CreateWorldContext()
{
	worldContexts.push_back(std::make_unique<WorldContext>());
	return *worldContexts.back();
}

void Engine::DestroyWorldContext(WorldContext& context)
{
	const auto found = std::find_if(worldContexts.begin(), worldContexts.end(),
		[&context](const std::unique_ptr<WorldContext>& owned) { return owned.get() == &context; });
	assert(found != worldContexts.end() && "이 Engine이 만든 WorldContext가 아니다.");
	if (found == worldContexts.end()) { return; }

	// 실행 중 파괴는 교체와 같은 정리를 한다.
	(*found)->SetWorld(nullptr);
	worldContexts.erase(found);
}

Viewport& Engine::AddViewport(std::unique_ptr<Viewport> viewport)
{
	assert(viewport != nullptr && "빈 뷰포트는 넘기지 않는다.");
	viewports.push_back(std::move(viewport));
	return *viewports.back();
}

bool Engine::Initialize(bool enableGui)
{
	if (!RegisterEngineComponentTypes(componentTypeRegistry))
	{
		Log::Write(LogLevel::Error, "Engine", "Component type registration failed");
		return false;
	}

	// 게임 타입이 엔진 타입을 부모로 삼을 수 있으므로 엔진 타입 뒤에 등록한다.
	if (registerGameComponentTypes != nullptr && !registerGameComponentTypes(componentTypeRegistry))
	{
		Log::Write(LogLevel::Error, "Engine", "Game component type registration failed");
		return false;
	}

	if (!RegisterEngineWidgetTypes(widgetTypeRegistry, panelSlotTypeRegistry))
	{
		Log::Write(LogLevel::Error, "Engine", "Widget type registration failed");
		return false;
	}

	// 표시 조건은 같은 타입의 다른 속성을 가리키므로, 게임 타입까지 모두 등록한 뒤 한 번에 검사한다.
	// 잘못된 조건을 한 번에 모두 로그로 남기도록 세 등록부를 모두 검사한 뒤 판단한다.
	const bool areComponentConditionsValid = componentTypeRegistry.ValidateFieldConditions();
	const bool areWidgetConditionsValid = widgetTypeRegistry.ValidateFieldConditions();
	const bool arePanelSlotConditionsValid = panelSlotTypeRegistry.ValidateFieldConditions();
	if (!areComponentConditionsValid || !areWidgetConditionsValid || !arePanelSlotConditionsValid)
	{
		Log::Write(LogLevel::Error, "Engine", "Field display condition is invalid");
		return false;
	}

	if (!joltRuntime.Initialize()) { return false; }

	// 창 초기화가 메인 스레드의 COM 방식을 정하므로, COM을 쓰는 오디오보다 먼저 한다.
	if (!windowsApplication.Initialize(initialWindowMode)) { return false; }

	// 출력 장치가 없어도 화면과 입력은 동작해야 하므로 경고만 남기고 계속한다.
	if (!audioSystem.Initialize())
	{
		Log::Write(LogLevel::Warning, "Engine", "Audio is disabled");
	}

	int clientWidth = 0;
	int clientHeight = 0;
	if (!windowsApplication.GetClientSize(clientWidth, clientHeight) || clientWidth <= 0 || clientHeight <= 0)
	{
		Log::Write(LogLevel::Error, "Engine", "Invalid client size for rendering");
		return false;
	}

	// 렌더러는 Init 중 현재 ImGui Context에 출력 백엔드를 등록하므로 Context를 먼저 만든다.
	if (enableGui)
	{
		// 읽기 실패 이유는 LoadFont가 로그로 남긴다. 글꼴이 없어도 GUI는 영문으로 동작한다.
		if (!imguiSystem.Initialize(windowsApplication.GetWindowHandle(), AssetManager::Get().LoadFont(DefaultGuiFontPath)))
		{
			Log::Write(LogLevel::Error, "Engine", "ImGui initialization failed");
			return false;
		}

		// Context가 생긴 뒤부터 창 메시지를 ImGui에도 전달한다. Shutdown에서 Context보다 먼저 뺀다.
		windowsApplication.SetMessageHook(&ImGuiSystem::HandleWindowMessage);
	}

	std::unique_ptr<Hakko::D3D12Renderer> newRenderer = std::make_unique<Hakko::D3D12Renderer>(Hakko::RenderLimits{});
	// 렌더러 초기화에서 예약 리소스와 그리기 설정을 읽으므로 DataHub를 먼저 준비한다.
	shouldFinalizeDataHub = true;
	if (!Hakko::DataHub::Init())
	{
		Log::Write(LogLevel::Error, "Engine", "DataHub initialization failed");
		return false;
	}

	// 렌더러는 Init 때 있는 DataBox 타입만 데이터 칸을 만들므로 털 타입을 먼저 등록한다.
	FurRendering::RegisterDataBoxTypes();
	// 털 셰이더 등록에 실패해도 털만 쓸 수 없고 나머지는 동작하므로 엔진 초기화는 계속한다. 실패 이유는 함수가 남긴다.
	if (!FurRendering::RegisterShaders()) { Log::Write(LogLevel::Warning, "Engine", "Shell fur is disabled"); }
	// 파티클도 같은 순서로 등록한다. 셰이더 등록에 실패하면 파티클만 그리지 않는다.
	ParticleRendering::RegisterDataBoxTypes();
	if (!ParticleRendering::RegisterShaders()) { Log::Write(LogLevel::Warning, "Engine", "Particles are disabled"); }

	if (!newRenderer->Init(windowsApplication.GetWindowHandle(), clientWidth, clientHeight))
	{
		Log::Write(LogLevel::Error, "Engine", "D3D12 renderer initialization failed");
		// Init에 실패한 렌더러는 GPU 펜스 상태를 보장할 수 없어 Finalize하지 않는다.
		return false;
	}

	renderer = std::move(newRenderer);
	renderWidth = clientWidth;
	renderHeight = clientHeight;

	Log::Write(LogLevel::Info, "Engine", "D3D12 renderer initialized");

	// 렌더러는 ImGui 모듈 준비에 실패해도 Init 성공을 반환하므로 따로 확인한다.
	// 실패해도 저장한 렌더러는 Shutdown에서 Finalize된다.
	if (enableGui)
	{
		if (!imguiSystem.IsRendererBackendReady())
		{
			Log::Write(LogLevel::Error, "Engine", "Renderer ImGui backend is not ready");
			return false;
		}
	}

	if (!RenderScene::CreateShadowAtlases(shadowAtlases))
	{
		Log::Write(LogLevel::Error, "Engine", "Shadow atlas registration failed");
		return false;
	}

	ConfigureDefaultRenderPasses(0U);

	return true;
}

int Engine::RunFrameLoop(IApplication& application)
{
	Log::Write(LogLevel::Info, "Engine", "Run loop started");

	// 초기화와 World 구성 시간을 첫 측정에서 빼려고 루프 직전에 만든다.
	FrameTimer frameTimer;
	// 프레임 루프 시작부터 누적한 실제 경과 초다. 셰이더의 g_Time으로 보낸다.
	// float에 작은 델타를 오래 더하면 오차가 쌓이므로 double로 누적하고 보낼 때만 float로 바꾼다.
	double elapsedSeconds = 0.0;
	int exitCode = 0;

	while (windowsApplication.ProcessMessages(exitCode))
	{
		// ----------
		// 종료 확인
		// ----------
		// 창 닫기에 답하는 것은 앱이다. 바로 닫지 않으려는 앱(예: 저장 여부를 묻는 에디터)은 나중에 RequestExit를 부른다.
		if (windowsApplication.TakeCloseRequest()) { application.OnCloseRequested(*this); }
		if (exitRequested) { break; }

		// ----------
		// 렌더 가능 여부와 크기 반영
		// ----------
		// 최소화 중이거나 클라이언트 크기가 0이면 이번 프레임은 그리지 않는다.
		int clientWidth = 0;
		int clientHeight = 0;
		bool canRender = false;
		if (!windowsApplication.IsMinimized())
		{
			if (!windowsApplication.GetClientSize(clientWidth, clientHeight))
			{
				Log::Write(LogLevel::Error, "Engine", "Failed to get client size for rendering");
				return 1;
			}

			canRender = clientWidth > 0 && clientHeight > 0;
		}

		if (canRender && (clientWidth != renderWidth || clientHeight != renderHeight))
		{
			renderer->OnResize(clientWidth, clientHeight);
			renderWidth = clientWidth;
			renderHeight = clientHeight;
		}

		// ----------
		// 애플리케이션 갱신
		// ----------
		// GUI 프레임은 렌더 가능한 프레임에서만 연다. 연 프레임은 아래에서 반드시 닫는다.
		const bool runsGuiFrame = canRender && imguiSystem.IsInitialized();
		if (runsGuiFrame)
		{
			// 파일을 끄는 동안에는 창에 마우스 이동 메시지가 오지 않으므로 드래그 좌표를 ImGui에 직접 알린다.
			const FileDragState& fileDrag = windowsApplication.GetFileDragState();
			if (fileDrag.isDragging || fileDrag.wasDropped)
			{
				imguiSystem.SetMousePosition(fileDrag.position.x, fileDrag.position.y);
			}

			// 모니터를 옮기거나 배율 설정을 바꾸면 달라지므로 프레임마다 확인한다. 같은 값이면 SetDpiScale이 바로 돌아온다.
			imguiSystem.SetDpiScale(windowsApplication.GetDpiScale());
			imguiSystem.BeginFrame();
		}

		// 놓아도 되는지는 앱이 프레임마다 OnGui에서 다시 알린다. 알리지 않은 프레임은 받지 않는다.
		windowsApplication.SetFileDropAccepted(false);

		// 그리지 않는 프레임에도 애플리케이션과 시간을 갱신한다.
		const float deltaSeconds = frameTimer.Tick();
		elapsedSeconds += deltaSeconds;
		application.OnUpdate(windowsApplication.GetInputState(), deltaSeconds);
		UpdateWorldContexts(deltaSeconds, Vector2{ static_cast<float>(clientWidth), static_cast<float>(clientHeight) });
		audioSystem.Update();

		if (runsGuiFrame)
		{
			application.OnGui();
			// 게임 코드의 ImGui 창은 앱 UI 위에 그린다. 플레이를 시작한 World만 그리며, 일시정지한 칸도 그린다.
			for (const std::unique_ptr<WorldContext>& context : worldContexts)
			{
				World* world = context->GetWorld();
				if (world != nullptr && world->HasBegunPlay()) { world->DrawGui(); }
			}
			// ImGui는 커서를 직접 바꾸지 않으므로 이번 프레임에 원하는 모양을 창에 넘긴다.
			// 이 값은 ImGui::Render 전까지만 유효하므로 RenderFrame보다 먼저 읽는다.
			windowsApplication.SetCursorShape(imguiSystem.GetRequestedCursorShape());
			imguiSystem.RenderFrame();
		}
		// 게임 코드의 요청(Tick)과 에디터의 카메라 조작 시작(OnGui)을 같은 프레임에 반영하도록 둘 다 끝난 뒤 적용한다.
		ApplyCursorMode();

		if (!canRender) { continue; }

		// ----------
		// 장면 준비와 렌더링
		// ----------
		const ViewportRect renderArea{ 0.0f, 0.0f, static_cast<float>(clientWidth), static_cast<float>(clientHeight) };

		// 요청이 없거나 장면 준비를 건너뛰면 이전 장면이 남지 않도록 초기화한다.
		Hakko::DataHub::ClearOpaqueDrawRequests();
		Hakko::DataHub::ClearTranslucentDrawRequests();
		Hakko::DataHub::ClearScreenDrawRequests();
		Hakko::DataHub::ClearShadowDrawRequests();
		// 렌더러는 디버그 요청 목록을 스스로 비우지 않으므로 지난 프레임의 디버그 도형과 외곽선이 남지 않게 비운다.
		Hakko::DataHub::ClearDebugDrawRequests();
		Hakko::DataHub::ClearDebugMaskDrawRequests();
		// 그리기 요청을 비운 뒤에도 남는 깊이 출력과 캐스케이드 범위를 초기화한다.
		for (std::uint8_t cascade = 0; cascade < RENDER_BUILTIN_CSM_MAX; ++cascade)
		{
			Hakko::DataHub::RTB_SetShadowCascade shadow{};
			shadow.enable = false;
			shadow.cascade = cascade;
			Hakko::DataHub::SendRTB(shadow);
		}
		// 로컬 그림자 출력도 장면이 매 프레임 다시 켜므로 모두 끈다. 장면이 없는 프레임에 빈 깊이 맵을 지우지 않게 한다.
		for (Hakko::DataHub::RTB_ActionDraw& action : Hakko::DataHub::LayerList[0].actionLocalSDWs) { action.output.useDS = false; }
		Hakko::DataHub::SetLayerBackground(0);
		Hakko::DataHub::SetLayerCompositeTarget({});
		Hakko::DataHub::SetLayerViewport(Hakko::DataHub::Layer_Viewport{ renderArea.x, renderArea.y, renderArea.width, renderArea.height });
		// 레이어 0은 장면을 그리지 않는 프레임에도 남으므로, 지난 프레임의 계산 칸이 해제된 버퍼로 돌지 않게 먼저 끈다.
		PreComputeSlotAllocator::DisableAll(0);

		// 뷰포트마다 레이어 하나에 장면을 그린다. 준비에 성공한 요청만 0번부터 빈칸 없이 채운다.
		// 건너뛴 요청이 쓰던 칸은 다음 요청이 덮거나 아래 축소로 사라진다. 방향광 그림자는 레이어 0에만 있다.
		std::uint8_t nextLayer = 0U;
		std::vector<SceneRenderRequest> captureRequests;
		// 캡처를 이미 모은 장면이다. 같은 World를 여러 뷰포트가 보여도 캡처는 한 번만 그린다.
		std::vector<const RenderScene*> capturedScenes;
		// 장면 준비에 성공한 뷰포트다. UI를 같은 레이어에, 장면과 같은 카메라로 그린다.
		struct RenderedViewport
		{
			Viewport* viewport = nullptr;
			std::uint8_t layer = 0U;
			CameraViewInfo camera;
		};
		std::vector<RenderedViewport> renderedViewports;
		for (const std::unique_ptr<Viewport>& viewport : viewports)
		{
			std::optional<SceneRenderRequest> request = BuildSceneRenderRequest(*viewport);
			if (!request.has_value()) { continue; }
			if (nextLayer >= RENDER_LAYER_MAX)
			{
				Log::Write(LogLevel::Warning, "Engine", "Too many viewports");
				break;
			}

			ResizeRenderLayers(nextLayer + 1U);
			const FramePreparationResult result = PrepareRenderRequest(*request, renderArea, shadowAtlases, nextLayer, static_cast<float>(elapsedSeconds));
			if (result == FramePreparationResult::Failed) { return 1; }
			if (result != FramePreparationResult::Ready) { continue; }
			renderedViewports.push_back({ viewport.get(), nextLayer, request->view.camera });
			++nextLayer;

			// 그린 World의 캡처를 함께 그린다. 게임과 에디터 Play가 같은 경로를 쓴다.
			RenderScene& scene = request->scene.get();
			if (std::find(capturedScenes.begin(), capturedScenes.end(), &scene) == capturedScenes.end())
			{
				capturedScenes.push_back(&scene);
				scene.CollectCaptureRequests(captureRequests);
			}
		}

		// 캡처는 뷰포트 다음 칸부터 같은 방식으로 채운다.
		for (const SceneRenderRequest& capture : captureRequests)
		{
			if (nextLayer >= RENDER_LAYER_MAX)
			{
				Log::Write(LogLevel::Warning, "Engine", "Too many scene capture requests");
				break;
			}
			if (capture.target == nullptr)
			{
				Log::Write(LogLevel::Error, "Engine", "Scene capture request has no render target");
				continue;
			}

			ResizeRenderLayers(nextLayer + 1U);
			const FramePreparationResult result = PrepareRenderRequest(capture, renderArea, shadowAtlases, nextLayer, static_cast<float>(elapsedSeconds));
			if (result == FramePreparationResult::Failed) { return 1; }
			if (result == FramePreparationResult::Ready)
			{
				// 지난 프레임에 뷰포트가 쓰던 레이어면 그 UI 요청이 남아 있다.
				Hakko::DataHub::ClearScreenDrawRequests(nextLayer);
				++nextLayer;
			}
		}

		// 레이어 0은 그린 뷰포트가 없어도 남긴다. 이번 프레임에 쓰지 않은 레이어는 없애 이전 영상이 합성되지 않게 한다.
		ResizeRenderLayers((std::max)(nextLayer, std::uint8_t{ 1U }));

		// ----------
		// UI 배치와 그리기
		// ----------
		// 같은 World를 여러 뷰포트가 보면 배치 결과를 서로 덮어쓰므로, 뷰포트마다 배치한 직후에 그린다.
		const Vector2 clientSize{ static_cast<float>(clientWidth), static_cast<float>(clientHeight) };
		WidgetDrawList widgetDrawList;
		for (const RenderedViewport& rendered : renderedViewports)
		{
			Viewport& viewport = *rendered.viewport;
			const Vector2 outputSize = GetViewportOutputSize(viewport, clientSize);
			// 그리지 않는 뷰포트도 빈 목록으로 Submit해야 지난 프레임에 이 레이어에 보낸 UI 요청이 비워진다.
			widgetDrawList.clear();
			if (viewport.ShouldDrawWidgets())
			{
				LayoutAndPaintWorldWidgets(viewport, outputSize, rendered.camera, widgetDrawList);
				LayoutViewportWidgets(viewport, outputSize);
				PaintViewportWidgets(viewport, widgetDrawList);
			}

			// 레이어는 창 크기로 그려진 뒤 출력 대상 크기로 늘려진다. 출력 대상의 픽셀을 창의 픽셀로 바꿔 보낸다.
			const Vector2 outputToLayerScale{ clientSize.x / outputSize.x, clientSize.y / outputSize.y };
			widgetRenderer.Submit(widgetDrawList, rendered.layer, outputToLayerScale);
		}

		// 장면이 없어도 같은 프레임의 자원 요청과 GUI를 처리한다.
		renderer->Sketch();
		renderer->Render();
	}

	return exitCode;
}

void Engine::UpdateWorldContexts(float deltaSeconds, const Vector2& clientSize)
{
	// 갱신 중에 칸이 만들어지면 목록이 늘어난다. 반복자가 무효가 되지 않게 번호로 돈다.
	for (std::size_t index = 0; index < worldContexts.size(); ++index)
	{
		WorldContext& context = *worldContexts[index];
		// 지난 프레임에 게임 코드가 OpenLevel로 남긴 요청이면 이 칸의 World를 먼저 바꾼다. 멈춘 칸에 남은 요청도 처리한다.
		context.ProcessOpenRequest();
		// 게임이 끝나기를 요청했고 칸에 처리 함수가 없으면 프로그램을 끝낸다. 에디터 Play 칸은 Play만 멈춘다.
		if (context.ProcessQuitGameRequest()) { RequestExit(); }
		World* world = context.GetWorld();
		if (world == nullptr) { continue; }

		// 멈춘 칸의 World는 소리도 멈춘다. 상태가 그대로이거나 연결 전(묶음 없음)이면 아무 일도 하지 않는다.
		audioSystem.SetSoundGroupPaused(world->GetSoundGroup(), !context.IsRunning());
		// 멈춘 칸은 갱신하지 않는다. 멈춘 칸은 편집 중이거나 일시정지한 World다.
		if (!context.IsRunning()) { continue; }

		// 이 칸을 보여 주는 뷰포트가 만든 입력을 건넨다. 그런 뷰포트가 없거나 입력을 주지 않으면 누르던 키를 뗀다.
		// UI가 먼저 마우스 버튼을 받고, World의 게임 코드는 UI가 가져가지 않은 입력만 받는다.
		bool receivedInput = false;
		for (const std::unique_ptr<Viewport>& viewport : viewports)
		{
			if (viewport->GetWorldContext() != &context) { continue; }

			InputState gameInput;
			if (viewport->BuildGameInput(windowsApplication.GetInputState(), gameInput))
			{
				// 창에 바로 그리는 뷰포트(렌더 타깃 없음) 위에는 ImGui가 겹쳐 그려진다. 위에 있는 UI부터 입력을 가져가므로 ImGui가 쓴 입력을 먼저 뺀다.
				// 게임이 커서를 잡았으면 ImGui 창을 조작할 수 없으므로 빼지 않는다.
				if (viewport->GetRenderTarget() == nullptr && world->GetCursorMode() != CursorMode::Captured) { imguiSystem.ConsumeCapturedInput(gameInput); }
				RouteWidgetInput(*viewport, *world, clientSize, gameInput);
				world->SetInput(gameInput);
				receivedInput = true;
				break;
			}
		}
		if (!receivedInput) { world->ReleaseInput(); }
		if (!world->HasBegunPlay())
		{
			// 엔진이 돌리는 World만 소리를 낸다. 첫 BeginPlay 전에 한 번 연결한다.
			// audioSystem은 worldContexts보다 먼저 선언되고 Shutdown에서 칸을 비운 뒤 닫으므로 World보다 오래 산다.
			if (world->GetAudioSystem() == nullptr) { world->SetAudioSystem(&audioSystem); }
			world->BeginPlay();
		}
		world->Update(deltaSeconds);

		// 이 칸을 보여 주는 뷰포트 중 처음으로 청취 자세를 준 것을 이 World의 청취자로 쓴다.
		// 갱신 뒤에 정해야 이번 프레임에 움직인 위치로 듣는다. 아무도 주지 않으면 이전 자세를 유지한다.
		for (const std::unique_ptr<Viewport>& viewport : viewports)
		{
			if (viewport->GetWorldContext() != &context) { continue; }

			AudioListenerPose pose;
			if (viewport->BuildAudioListener(pose))
			{
				audioSystem.SetSoundGroupListenerPose(world->GetSoundGroup(), pose.position, pose.forward, pose.up);
				break;
			}
		}
	}
}

void Engine::ApplyCursorMode()
{
	CursorMode mode = CursorMode::Visible;
	for (const std::unique_ptr<Viewport>& viewport : viewports)
	{
		// false를 준 뷰포트가 값을 남겨도 쓰지 않도록 뷰포트마다 따로 받는다.
		CursorMode requested = CursorMode::Visible;
		if (viewport->BuildCursorMode(requested))
		{
			mode = requested;
			break;
		}
	}
	// 같은 상태면 WindowsApplication이 아무 일도 하지 않는다.
	windowsApplication.SetCursorMode(mode);
}

void Engine::EndPlayWorldContexts()
{
	for (const std::unique_ptr<WorldContext>& context : worldContexts)
	{
		if (World* world = context->GetWorld()) { world->EndPlay(); }
	}
}

bool Engine::Shutdown()
{
	// 앱 정리 뒤 남은 World를 파괴한다. 종료 중이므로 장면 제출만 멈추고, 데이터는 DataHub 종료에서 정리한다.
	for (const std::unique_ptr<WorldContext>& context : worldContexts)
	{
		if (World* world = context->GetWorld()) { world->GetRenderScene().ClearObjectDataIds(); }
	}
	// 뷰포트는 칸을 가리키므로 칸보다 먼저 파괴한다.
	viewports.clear();
	worldContexts.clear();

	if (renderer)
	{
		renderer->Finalize();
	}
	if (shouldFinalizeDataHub)
	{
		Hakko::DataHub::Finalize();
		shadowAtlases = {};
		shouldFinalizeDataHub = false;
	}
	renderer.reset();

	// 파괴된 Context로 창 메시지가 가지 않도록 Context보다 먼저 훅을 뺀다.
	windowsApplication.SetMessageHook(nullptr);

	// 렌더러 Finalize가 ImGui 텍스처를 정리한 뒤에 Context를 파괴한다.
	imguiSystem.Shutdown();

	// Run에서 애플리케이션 정리가 끝난 뒤 장치를 닫는다.
	audioSystem.Shutdown();

	// Run에서 애플리케이션 정리가 끝난 뒤 Jolt의 전역 등록을 해제한다.
	joltRuntime.Shutdown();

	return windowsApplication.Shutdown();
}
