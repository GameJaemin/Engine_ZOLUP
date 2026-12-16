#include "AssetPreviewViewport.h"

#include "Camera/CameraViewInfo.h"
#include "Core/Math/AABB.h"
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
	constexpr float VerticalFovDegrees = 60.0f;
	constexpr float NearClipDistance = 1.0f;
	// FrameBounds가 대상의 크기로 삼는 반지름의 최솟값(cm)이다. EditorViewport::FocusOn과 같다.
	constexpr float MinimumFrameRadius = 10.0f;
	// 둘레를 돌며 보므로 꽉 차지 않게 맞춘 거리에 곱하는 여유 배율이다.
	constexpr float FrameMarginRatio = 1.5f;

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
	view.camera.verticalFovDegrees = VerticalFovDegrees;
	view.camera.nearClipDistance = NearClipDistance;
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
	distance = std::clamp(distance * std::pow(ZoomRatioPerStep, wheelSteps), minDistance, maxDistance);
}

void AssetPreviewViewport::FrameBounds(const AABB& bounds)
{
	// 상자를 감싸는 구의 반지름이다. 점에 가까운 상자에서도 카메라가 대상에 붙지 않게 최솟값을 둔다.
	const float radius = (std::max)((bounds.maximum - bounds.minimum).Length() * 0.5f, MinimumFrameRadius);
	// 구가 세로 시야에 딱 들어오는 거리와, 구 앞쪽이 near에 잘리지 않는 거리 중 먼 쪽이다(EditorViewport::FocusOn과 같은 식).
	const float fittedDistance = (std::max)(radius / std::tan(ToRadians(VerticalFovDegrees * 0.5f)), radius + NearClipDistance);
	distance = fittedDistance * FrameMarginRatio;
	minDistance = distance * MinZoomRatio;
	maxDistance = distance * MaxZoomRatio;
}
