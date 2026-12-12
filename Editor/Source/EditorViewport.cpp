#include "EditorViewport.h"

#include "Core/Math/EulerAngles.h"
#include "Core/Math/MathUtility.h"
#include "Core/Math/Matrix4x4.h"
#include "EditorVisibility.h"
#include "GameObject.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "SelectionHighlight.h"
#include "World.h"
#include "WorldContext.h"

#include <algorithm>
#include <cmath>

namespace
{
	// FocusOn이 대상의 크기로 삼는 반지름의 최솟값(cm)이다.
	constexpr float MinimumFocusRadius = 10.0f;
	// FocusOn 이동이 시작부터 도착까지 걸리는 시간(초)이다.
	constexpr float FocusTransitionSeconds = 0.25f;
	// 직교 뷰에서 카메라를 보는 중심보다 이만큼(cm) 뒤에 둔다. far의 절반이라 중심 앞뒤가 모두 보인다.
	constexpr float OrthographicCameraDistance = 50000.0f;

	bool IsMouseButton(Key key)
	{
		return key == Key::MouseLeft || key == Key::MouseRight || key == Key::MouseMiddle;
	}

	Vector3 GetForward(const Quaternion& rotation)
	{
		const Matrix4x4 matrix = Matrix4x4::CreateFromQuaternion(rotation);
		return { matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] };
	}

	Quaternion GetViewTypeRotation(EditorViewType viewType)
	{
		EulerAngles angles;
		switch (viewType)
		{
		case EditorViewType::Top: angles.pitch = 90.0f; break;
		case EditorViewType::Bottom: angles.pitch = -90.0f; break;
		case EditorViewType::Front: angles.yaw = 180.0f; break;
		case EditorViewType::Left: angles.yaw = -90.0f; break;
		case EditorViewType::Right: angles.yaw = 90.0f; break;
		case EditorViewType::Back:
		case EditorViewType::Perspective: break;
		}
		return Quaternion::CreateFromEulerAngles(angles);
	}
}

EditorViewport::EditorViewport(const EditorSelection& inSelection, const EditorVisibility& inVisibility, int index)
	: selection(inSelection)
	, visibility(inVisibility)
	, renderTargetName(L"Editor.SceneViewport" + std::to_wstring(index + 1))
{
	SetRenderTarget(&renderTarget);
}

bool EditorViewport::BuildSceneView(SceneView& view)
{
	isShowingGameCamera = false;
	// 패널이 이번 프레임에 렌더 타깃을 준비했을 때만 그린다.
	if (!shouldRenderScene) { return false; }

	// 게임 창은 게임 화면 그대로 보여 주므로 에디터 표시를 넣지 않는다. 활성 카메라가 없으면 아래 에디터 카메라로 본다.
	if (playRole == EditorViewportPlayRole::GameView && Viewport::BuildSceneView(view))
	{
		isShowingGameCamera = true;
		return true;
	}

	view.camera = camera.GetCameraViewInfo();
	if (showFlags.selectionOutline) { AppendSelectionHighlight(selection, view.debugDraws); }

	// 자신이나 조상이 숨겨진 객체를 모두 넣어, 렌더러는 목록에 있는지만 보면 되게 한다.
	if (const WorldContext* context = GetWorldContext())
	{
		if (const World* world = context->GetWorld())
		{
			for (const std::unique_ptr<GameObject>& object : world->GetGameObjects())
			{
				if (visibility.IsHidden(*object)) { view.hiddenGameObjects.insert(object.get()); }
			}
		}
	}
	return true;
}

bool EditorViewport::BuildGameInput(const InputState& windowInput, InputState& gameInput)
{
	if (playRole == EditorViewportPlayRole::EditorView || isViewportCameraActive) { return false; }

	// ImGui는 클릭한 프레임의 끝에서 포커스를 옮긴다. 마우스를 누른 프레임은 이미지 위에서 눌렀는지로 먼저 판단해,
	// 다른 창으로 가는 클릭이 게임에 들어가거나 이 창으로 돌아오는 첫 클릭을 놓치지 않게 한다.
	const bool hasMousePress = std::ranges::any_of(windowInput.GetFrameEvents(), [](const KeyEvent& event)
		{ return IsMouseButton(event.key) && event.type == KeyEventType::Pressed; });
	const bool receivesInput = hasMousePress ? isImageHovered : isPanelFocused;
	if (!receivesInput) { return false; }
	if (!Viewport::BuildGameInput(windowInput, gameInput)) { return false; }

	// World는 렌더 타깃 기준 좌표를 받으므로 창 좌표에서 이미지 위치를 뺀다.
	if (const std::optional<MouseCoordinates> mouse = gameInput.GetMousePosition())
	{
		gameInput.RecordMousePosition(mouse->x - static_cast<int>(std::lround(imageOrigin.x)),
			mouse->y - static_cast<int>(std::lround(imageOrigin.y)));
	}
	return true;
}

bool EditorViewport::BuildCursorMode(CursorMode& mode)
{
	if (isViewportCameraActive)
	{
		mode = CursorMode::Captured;
		return true;
	}
	if (playRole != EditorViewportPlayRole::GameView || !isPanelFocused) { return false; }
	return Viewport::BuildCursorMode(mode);
}

bool EditorViewport::BuildAudioListener(AudioListenerPose& pose)
{
	switch (playRole)
	{
	case EditorViewportPlayRole::GameView:
		// 다른 창이나 패널로 포커스가 가도 게임 기준으로 계속 듣는다.
		if (Viewport::BuildAudioListener(pose)) { return true; }
		break;
	case EditorViewportPlayRole::EditorView:
		// Play 중에는 게임 창 하나만 듣는 위치를 준다.
		return false;
	case EditorViewportPlayRole::Editing:
		// 포커스를 잃으면 false라 엔진이 마지막 자세를 유지한다. 다른 패널을 눌러도 듣는 위치가 튀지 않는다.
		if (!isPanelFocused) { return false; }
		break;
	}

	const CameraViewInfo view = camera.GetCameraViewInfo();
	pose = MakeAudioListenerPose(view.position, view.rotation);
	return true;
}

bool EditorViewport::UpdateCamera(const InputState& input, float deltaTime)
{
	const bool wasViewportCameraActive = isViewportCameraActive;
	hasViewportCameraPress = false;

	for (const KeyEvent& event : input.GetFrameEvents())
	{
		const bool isCameraButton = event.key == Key::MouseRight || event.key == Key::MouseMiddle;
		hasViewportCameraPress = hasViewportCameraPress || (isCameraButton && event.type == KeyEventType::Pressed);
	}

	// 둘 중 하나라도 눌려 있으면 조작을 유지한다. 회전하다가 휠 버튼을 더 눌렀다 떼도 끊기지 않는다.
	const bool isCameraButtonDown = input.IsKeyDown(Key::MouseRight) || input.IsKeyDown(Key::MouseMiddle);
	hasViewportCameraPress = hasViewportCameraPress && isCameraButtonDown;
	isViewportCameraActive = isViewportCameraActive && isCameraButtonDown;

	// 휠은 패널의 포커스와 관계없이 마우스가 이미지 위에 있으면 받는다.
	// 카메라 조작 중에는 커서를 숨기므로 이미지 위가 아니어도 받는다.
	// 게임 카메라로 그리는 동안은 보이지 않는 에디터 카메라가 움직이지 않게 받지 않는다.
	const bool allowWheel = !isShowingGameCamera && (isImageHovered || isViewportCameraActive);
	cameraController.Update(camera, input, deltaTime, isViewportCameraActive, allowWheel);
	UpdateFocusTransition(deltaTime);
	return wasViewportCameraActive && !isViewportCameraActive;
}

bool EditorViewport::TryBeginCameraControl(bool wasImageCameraPressed)
{
	if (isShowingGameCamera || !hasViewportCameraPress || !wasImageCameraPressed) { return false; }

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
		// SetViewType이 보던 중심을 다시 계산할 수 있게 직교 뷰의 카메라 거리를 항상 같게 둔다.
		distance = OrthographicCameraDistance;
	}

	focusTransition = FocusTransition{ view.position, center - forward * distance, 0.0f };
}

void EditorViewport::SetViewType(EditorViewType newViewType)
{
	if (newViewType == viewType) { return; }

	focusTransition.reset();
	const CameraViewInfo view = camera.GetCameraViewInfo();
	if (newViewType == EditorViewType::Perspective)
	{
		camera.SetProjectionMode(CameraProjectionMode::Perspective);
		camera.SetPosition(savedPerspectivePosition);
		camera.SetRotation(savedPerspectiveRotation);
		viewType = newViewType;
		return;
	}

	// 보던 중심이다. 원근에서는 카메라 위치, 직교에서는 카메라 앞 OrthographicCameraDistance 지점이다.
	Vector3 pivot = view.position;
	if (viewType == EditorViewType::Perspective)
	{
		savedPerspectivePosition = view.position;
		savedPerspectiveRotation = view.rotation;
	}
	else
	{
		pivot = view.position + GetForward(view.rotation) * OrthographicCameraDistance;
	}

	const Quaternion rotation = GetViewTypeRotation(newViewType);
	camera.SetProjectionMode(CameraProjectionMode::Orthographic);
	camera.SetRotation(rotation);
	camera.SetPosition(pivot - GetForward(rotation) * OrthographicCameraDistance);
	viewType = newViewType;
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
	isImageHovered = false;
}

bool EditorViewport::PrepareRenderTarget(std::uint32_t width, std::uint32_t height)
{
	if (renderTarget.GetName().empty())
	{
		shouldRenderScene = renderTarget.Initialize(renderTargetName, width, height);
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
