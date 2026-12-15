#include "AssetPreviewViewport.h"

#include "Camera/CameraViewInfo.h"
#include "Core/Math/EulerAngles.h"
#include "Core/Math/Quaternion.h"
#include "Core/Math/Vector3.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace
{
	// 1픽셀 끌 때 도는 각도(도)다.
	constexpr float OrbitDegreesPerPixel = 0.4f;
	// 휠 한 칸에 거리에 곱하는 비율이다. 거리에 비례해 움직여 가까이서도 멀리서도 같은 느낌이 된다.
	constexpr float ZoomRatioPerStep = 0.9f;

	float ToRadians(float degrees)
	{
		return degrees * (std::numbers::pi_v<float> / 180.0f);
	}
}

AssetPreviewViewport::AssetPreviewViewport(std::wstring newRenderTargetName)
	: SubViewport(std::move(newRenderTargetName))
{
}

bool AssetPreviewViewport::BuildVisibleSceneView(SceneView& view)
{
	// EulerAngles 규칙대로 +Z를 yaw만큼 +X 쪽으로, pitch만큼 -Y 쪽으로 돌린 방향이 바라보는 방향이다.
	const float pitch = ToRadians(pitchDegrees);
	const float yaw = ToRadians(yawDegrees);
	const Vector3 forward{ std::cos(pitch) * std::sin(yaw), -std::sin(pitch), std::cos(pitch) * std::cos(yaw) };

	// 원점을 바라보도록 바라보는 방향의 반대쪽으로 물러난다.
	view.camera.position = Vector3{ -forward.x * distance, -forward.y * distance, -forward.z * distance };
	view.camera.rotation = Quaternion::CreateFromEulerAngles(EulerAngles{ pitchDegrees, yawDegrees, 0.0f });
	view.camera.projectionMode = CameraProjectionMode::Perspective;
	view.camera.verticalFovDegrees = 60.0f;
	view.camera.nearClipDistance = 1.0f;
	view.camera.farClipDistance = 10000.0f;
	view.backgroundColor = backgroundColor;
	return true;
}

bool AssetPreviewViewport::BuildGameInput(const InputState&, InputState&)
{
	return false;
}

void AssetPreviewViewport::Orbit(float deltaX, float deltaY)
{
	// 오른쪽으로 끌면 카메라가 오른쪽으로 돌고, 아래로 끌면 위에서 내려다보게 된다.
	yawDegrees = std::remainder(yawDegrees + deltaX * OrbitDegreesPerPixel, 360.0f);
	pitchDegrees = std::clamp(pitchDegrees + deltaY * OrbitDegreesPerPixel, MinPitchDegrees, MaxPitchDegrees);
}

void AssetPreviewViewport::Zoom(float wheelSteps)
{
	distance = std::clamp(distance * std::pow(ZoomRatioPerStep, wheelSteps), MinDistance, MaxDistance);
}
