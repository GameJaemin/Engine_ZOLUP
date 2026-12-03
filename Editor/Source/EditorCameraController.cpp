#include "EditorCameraController.h"

#include "Core/Math/EulerAngles.h"
#include "Core/Math/Matrix4x4.h"
#include "EditorCamera.h"
#include "Input/InputState.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace
{
	// 위아래로 넘어가 화면이 뒤집히지 않도록 pitch를 제한한다.
	constexpr float MaxPitch = 89.0f;
	// 직교 줌으로 조절할 수 있는 세로 범위의 최솟값과 최댓값(cm)이다.
	constexpr float MinOrthographicHeight = 1.0f;
	constexpr float MaxOrthographicHeight = 100000.0f;

	/** 이번 프레임에 button을 새로 눌렀으면 true다. 누른 프레임의 Raw 이동량에는 누르기 전 이동량이 섞일 수 있다. */
	bool WasPressedThisFrame(const InputState& input, Key button)
	{
		const std::vector<KeyEvent>& frameEvents = input.GetFrameEvents();
		return std::any_of(frameEvents.begin(), frameEvents.end(), [button](const KeyEvent& event)
		{
			return event.key == button && event.type == KeyEventType::Pressed;
		});
	}

	/** 이번 프레임의 Raw 이동량으로 회전을 계산한다. 회전할 것이 없으면 nullopt다. */
	std::optional<Quaternion> CalculateLookRotation(const Quaternion& currentRotation, const InputState& input, float mouseSensitivity)
	{
		const RawMouseDelta mouseDelta = input.GetRawMouseDelta();
		if (mouseDelta.x == 0 && mouseDelta.y == 0) { return std::nullopt; }
		if (WasPressedThisFrame(input, Key::MouseRight)) { return std::nullopt; }

		EulerAngles angles = currentRotation.ToEulerAngles();
		angles.yaw = std::remainder(angles.yaw + static_cast<float>(mouseDelta.x) * mouseSensitivity, 360.0f);
		angles.pitch = std::clamp(angles.pitch + static_cast<float>(mouseDelta.y) * mouseSensitivity, -MaxPitch, MaxPitch);
		angles.roll = 0.0f;
		return Quaternion::CreateFromEulerAngles(angles);
	}

	Vector3 CalculateMoveDelta(const InputState& input, const Vector3& forward, const Vector3& right, float deltaTime, float moveSpeed)
	{
		if (!std::isfinite(deltaTime) || deltaTime <= 0.0f) { return {}; }

		const float forwardInput = static_cast<float>(input.IsKeyDown(Key::W)) - static_cast<float>(input.IsKeyDown(Key::S));
		const float rightInput = static_cast<float>(input.IsKeyDown(Key::D)) - static_cast<float>(input.IsKeyDown(Key::A));
		const float upInput = static_cast<float>(input.IsKeyDown(Key::E)) - static_cast<float>(input.IsKeyDown(Key::Q));
		const Vector3 direction = forward * forwardInput + right * rightInput + Vector3{ 0.0f, upInput, 0.0f };
		const float directionLengthSquared = direction.Dot(direction);
		if (directionLengthSquared <= 0.0f) { return {}; }

		const Vector3 normalizedDirection = direction / std::sqrt(directionLengthSquared);
		return normalizedDirection * (moveSpeed * deltaTime);
	}

	/** 이번 프레임의 Raw 이동량으로 카메라의 오른쪽과 위쪽 방향 평행 이동을 계산한다. 카메라가 마우스를 따라간다. */
	Vector3 CalculatePanDelta(const InputState& input, const Vector3& right, const Vector3& up, float panDistancePerUnit)
	{
		if (WasPressedThisFrame(input, Key::MouseMiddle)) { return {}; }

		// Raw 이동량의 y는 아래가 양수이므로 위쪽 방향에는 부호를 뒤집는다.
		const RawMouseDelta mouseDelta = input.GetRawMouseDelta();
		return right * (static_cast<float>(mouseDelta.x) * panDistancePerUnit) - up * (static_cast<float>(mouseDelta.y) * panDistancePerUnit);
	}
}

void EditorCameraController::Update(EditorCamera& camera, const InputState& input, float deltaTime, bool allowDrag, bool allowWheel) const
{
	// 두 버튼을 함께 누르면 회전이 우선이다.
	const bool isLooking = allowDrag && input.IsKeyDown(Key::MouseRight);
	const bool isPanning = allowDrag && !isLooking && input.IsKeyDown(Key::MouseMiddle);
	const float wheelDelta = allowWheel ? input.GetMouseWheelDelta() : 0.0f;
	if (!isLooking && !isPanning && wheelDelta == 0.0f) { return; }

	const CameraViewInfo view = camera.GetCameraViewInfo();
	std::optional<Quaternion> lookRotation;
	if (isLooking)
	{
		lookRotation = CalculateLookRotation(view.rotation, input, mouseSensitivity);
		if (lookRotation.has_value())
		{
			camera.SetRotation(*lookRotation);
		}
	}

	// 이동 방향은 이번 프레임에 회전한 뒤의 방향을 쓴다.
	const Matrix4x4 rotation = Matrix4x4::CreateFromQuaternion(lookRotation.value_or(view.rotation));
	const Vector3 right{ rotation.m[0][0], rotation.m[0][1], rotation.m[0][2] };
	const Vector3 forward{ rotation.m[2][0], rotation.m[2][1], rotation.m[2][2] };
	Vector3 positionDelta = isLooking ? CalculateMoveDelta(input, forward, right, deltaTime, moveSpeed) : Vector3{};
	if (isPanning)
	{
		const Vector3 up{ rotation.m[1][0], rotation.m[1][1], rotation.m[1][2] };
		positionDelta += CalculatePanDelta(input, right, up, panDistancePerUnit);
	}

	if (wheelDelta != 0.0f)
	{
		if (view.projectionMode == CameraProjectionMode::Perspective)
		{
			positionDelta += forward * (wheelDelta * dollyDistancePerNotch);
		}
		else
		{
			const float zoomFactor = std::pow(orthographicZoomFactorPerNotch, wheelDelta);
			const float newHeight = std::clamp(view.orthographicHeight * zoomFactor, MinOrthographicHeight, MaxOrthographicHeight);
			camera.SetOrthographicHeight(newHeight);
		}
	}

	if (positionDelta.x != 0.0f || positionDelta.y != 0.0f || positionDelta.z != 0.0f)
	{
		camera.SetPosition(view.position + positionDelta);
	}
}
