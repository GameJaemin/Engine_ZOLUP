#include "EditorViewport.h"

#include "Input/InputState.h"
#include "Input/Key.h"
#include "SelectionHighlight.h"


EditorViewport::EditorViewport(const EditorSelection& inSelection)
	: selection(inSelection)
{
	SetRenderTarget(&renderTarget);
}

bool EditorViewport::BuildSceneView(SceneView& view)
{
	// 패널이 이번 프레임에 렌더 타깃을 준비했을 때만 그린다.
	if (!shouldRenderScene) { return false; }

	// Play 중에도 World의 활성 카메라가 아니라 에디터 카메라로 본다.
	view.camera = camera.GetCameraViewInfo();
	AppendSelectionHighlight(selection, view.debugDraws);
	return true;
}

bool EditorViewport::BuildGameInput(const InputState& windowInput, InputState& gameInput)
{
	if (!isPanelFocused || isViewportCameraActive) { return false; }

	return Viewport::BuildGameInput(windowInput, gameInput);
}

bool EditorViewport::UpdateCamera(const InputState& input, float deltaTime)
{
	const bool wasViewportCameraActive = isViewportCameraActive;
	hasViewportCameraPress = false;

	for (const KeyEvent& event : input.GetFrameEvents())
	{
		if (event.key != Key::MouseRight) { continue; }

		hasViewportCameraPress = event.type == KeyEventType::Pressed;
		isViewportCameraActive = false;
	}

	const bool isRightButtonDown = input.IsKeyDown(Key::MouseRight);
	hasViewportCameraPress = hasViewportCameraPress && isRightButtonDown;
	isViewportCameraActive = isViewportCameraActive && isRightButtonDown;

	cameraController.Update(camera, input, deltaTime, isViewportCameraActive);
	return wasViewportCameraActive && !isViewportCameraActive;
}

bool EditorViewport::TryBeginCameraControl(bool wasImageRightClicked)
{
	if (!hasViewportCameraPress || !wasImageRightClicked) { return false; }

	isViewportCameraActive = true;
	return true;
}

bool EditorViewport::StopCameraControl() noexcept
{
	const bool wasViewportCameraActive = isViewportCameraActive;
	hasViewportCameraPress = false;
	isViewportCameraActive = false;
	return wasViewportCameraActive;
}



void EditorViewport::ResetPanelFrameState()
{
	shouldRenderScene = false;
	isPanelFocused = false;
}

bool EditorViewport::PrepareRenderTarget(std::uint32_t width, std::uint32_t height)
{
	if (renderTarget.GetName().empty())
	{
		shouldRenderScene = renderTarget.Initialize(RenderTargetName, width, height);
	}
	else
	{
		shouldRenderScene = renderTarget.Resize(width, height);
	}

	return shouldRenderScene;
}

bool EditorViewport::ShutdownRenderTarget()
{
	shouldRenderScene = false;
	return renderTarget.Shutdown();
}
