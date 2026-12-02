#include "EditorViewport.h"

#include "Core/Math/MathUtility.h"
#include "Core/Math/Matrix4x4.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "SelectionHighlight.h"

#include <algorithm>
#include <cmath>

namespace
{
	// FocusOn이 대상의 크기로 삼는 반지름의 최솟값(cm)이다.
	constexpr float MinimumFocusRadius = 10.0f;
	// FocusOn 이동이 시작부터 도착까지 걸리는 시간(초)이다.
	constexpr float FocusTransitionSeconds = 0.25f;
}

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
	UpdateFocusTransition(deltaTime);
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

void EditorViewport::FocusOn(const AABB& bounds)
{
	const Vector3 center = (bounds.minimum + bounds.maximum) * 0.5f;
	// 상자를 감싸는 구의 반지름이다. 점에 가까운 상자에서도 카메라가 대상에 붙지 않게 최솟값을 둔다.
	const float radius = (std::max)((bounds.maximum - bounds.minimum).Length() * 0.5f, MinimumFocusRadius);

	const CameraViewInfo view = camera.GetCameraViewInfo();
	const Matrix4x4 rotation = Matrix4x4::CreateFromQuaternion(view.rotation);
	const Vector3 forward{ rotation.m[2][0], rotation.m[2][1], rotation.m[2][2] };

	// 구의 앞쪽 끝이 near보다 가까워져 잘리지 않는 가장 짧은 거리다.
	const float minimumDistance = radius + view.nearClipDistance;
	float distance = minimumDistance;
	if (view.projectionMode == CameraProjectionMode::Perspective)
	{
		const float halfFovRadians = Math::DegreesToRadians(view.verticalFovDegrees * 0.5f);
		distance = (std::max)(radius / std::tan(halfFovRadians), minimumDistance);
	}
	else
	{
		// 직교 투영은 거리로 크기가 변하지 않으므로 보이는 세로 범위를 구의 지름에 맞춘다.
		camera.SetOrthographicHeight(radius * 2.0f);
	}

	focusTransition = FocusTransition{ view.position, center - forward * distance, 0.0f };
}

void EditorViewport::UpdateFocusTransition(float deltaTime)
{
	if (!focusTransition.has_value()) { return; }

	if (isViewportCameraActive)
	{
		focusTransition.reset();
		return;
	}

	if (std::isfinite(deltaTime) && deltaTime > 0.0f)
	{
		focusTransition->elapsedSeconds += deltaTime;
	}

	const float alpha = (std::min)(focusTransition->elapsedSeconds / FocusTransitionSeconds, 1.0f);
	if (alpha >= 1.0f)
	{
		// 보간 오차 없이 도착 위치에 정확히 놓는다.
		camera.SetPosition(focusTransition->targetPosition);
		focusTransition.reset();
		return;
	}

	// 빠르게 출발해 도착할 때 느려지는 곡선(CubicOut)이다.
	const float remaining = 1.0f - alpha;
	const float eased = 1.0f - remaining * remaining * remaining;
	camera.SetPosition(Vector3::Lerp(focusTransition->startPosition, focusTransition->targetPosition, eased));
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
