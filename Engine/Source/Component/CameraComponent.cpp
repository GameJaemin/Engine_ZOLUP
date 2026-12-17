#include "CameraComponent.h"

#include "Camera/CameraViewInfo.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Transform.h"
#include "GameObject.h"
#include "Paths.h"
#include "World.h"

#include <cmath>
#include <filesystem>
#include <system_error>
#include <utility>

CameraComponent::~CameraComponent()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	World& world = owner->GetWorld();
	// 요청(World::PushCamera)은 약한 참조라 저절로 비므로 기본 카메라만 해제한다.
	if (world.GetDefaultCamera() == this)
	{
		world.SetDefaultCamera(nullptr);
	}
}

bool CameraComponent::SetVerticalFovDegrees(float newVerticalFovDegrees)
{
	if (!CameraProjection::IsValidVerticalFovDegrees(newVerticalFovDegrees)) { return false; }

	verticalFovDegrees = newVerticalFovDegrees;
	return true;
}

bool CameraComponent::SetOrthographicHeight(float newOrthographicHeight)
{
	if (!CameraProjection::IsValidOrthographicHeight(newOrthographicHeight)) { return false; }

	orthographicHeight = newOrthographicHeight;
	return true;
}

bool CameraComponent::SetNearClipDistance(float newNearClipDistance)
{
	return SetClipDistances(newNearClipDistance, farClipDistance);
}

bool CameraComponent::SetFarClipDistance(float newFarClipDistance)
{
	return SetClipDistances(nearClipDistance, newFarClipDistance);
}

bool CameraComponent::SetClipDistances(float newNearClipDistance, float newFarClipDistance)
{
	if (!CameraProjection::AreValidClipDistances(newNearClipDistance, newFarClipDistance)) { return false; }

	nearClipDistance = newNearClipDistance;
	farClipDistance = newFarClipDistance;
	return true;
}

bool CameraComponent::SetClipDistances(const Vector2& newClipDistances)
{
	return SetClipDistances(newClipDistances.x, newClipDistances.y);
}

bool CameraComponent::SetSaturation(float newSaturation)
{
	const bool isValid = std::isfinite(newSaturation) && newSaturation >= 0.0f && newSaturation <= 2.0f;
	if (!isValid) { return false; }

	saturation = newSaturation;
	return true;
}

namespace
{
	bool IsInRange(float value, float minValue, float maxValue)
	{
		return std::isfinite(value) && value >= minValue && value <= maxValue;
	}

	bool IsInRange(const Vector3& value, float minValue, float maxValue)
	{
		return IsInRange(value.x, minValue, maxValue) && IsInRange(value.y, minValue, maxValue) && IsInRange(value.z, minValue, maxValue);
	}

	/** value가 범위 안이면 target에 쓰고 true를 반환한다. */
	template <typename T>
	bool AssignInRange(T& target, const T& value, float minValue, float maxValue)
	{
		if (!IsInRange(value, minValue, maxValue)) { return false; }

		target = value;
		return true;
	}
}

bool CameraComponent::SetTonemapCurve(TonemapCurve newCurve)
{
	const int value = static_cast<int>(newCurve);
	if (value < static_cast<int>(TonemapCurve::ACES) || value > static_cast<int>(TonemapCurve::Clamp)) { return false; }

	colorGrading.curve = newCurve;
	return true;
}

bool CameraComponent::SetExposure(float newExposure) { return AssignInRange(colorGrading.exposure, newExposure, -10.0f, 10.0f); }
bool CameraComponent::SetTemperature(float newTemperature) { return AssignInRange(colorGrading.temperature, newTemperature, -1.0f, 1.0f); }
bool CameraComponent::SetTint(float newTint) { return AssignInRange(colorGrading.tint, newTint, -1.0f, 1.0f); }
bool CameraComponent::SetColorGain(const Vector3& newColorGain) { return AssignInRange(colorGrading.colorGain, newColorGain, 0.0f, 4.0f); }
bool CameraComponent::SetContrast(float newContrast) { return AssignInRange(colorGrading.contrast, newContrast, 0.0f, 3.0f); }
bool CameraComponent::SetVibrance(float newVibrance) { return AssignInRange(colorGrading.vibrance, newVibrance, -1.0f, 1.0f); }
bool CameraComponent::SetShadows(const Vector3& newShadows) { return AssignInRange(colorGrading.shadows, newShadows, -1.0f, 1.0f); }
bool CameraComponent::SetMidtones(const Vector3& newMidtones) { return AssignInRange(colorGrading.midtones, newMidtones, 0.1f, 4.0f); }
bool CameraComponent::SetHighlights(const Vector3& newHighlights) { return AssignInRange(colorGrading.highlights, newHighlights, 0.0f, 4.0f); }
bool CameraComponent::SetSharpness(float newSharpness) { return AssignInRange(sharpness, newSharpness, 0.0f, 1.0f); }

bool CameraComponent::SetPostProcessShaderPath(const std::string& newPath)
{
	// 렌더러는 처음 그릴 때 파일을 열고 그 실패를 엔진에 알리지 않으므로 지정할 때 거른다.
	if (!newPath.empty())
	{
		std::filesystem::path absolutePath;
		if (!Paths::GetAbsolutePath(newPath, absolutePath)) { return false; }

		std::error_code error;
		if (!std::filesystem::is_regular_file(absolutePath, error)) { return false; }
	}

	postProcessShaderPath = newPath;
	return true;
}

bool CameraComponent::SetPostProcessParameters(std::vector<float> newParameters)
{
	if (newParameters.size() > MaxPostProcessParameters) { return false; }
	for (const float parameter : newParameters)
	{
		if (!std::isfinite(parameter)) { return false; }
	}

	postProcessParameters = std::move(newParameters);
	return true;
}

std::vector<PostProcessPass> CameraComponent::MakePostProcessPasses() const
{
	if (postProcessShaderPath.empty()) { return {}; }

	return { PostProcessPass{ postProcessShaderPath, postProcessParameters } };
}

bool CameraComponent::GetCameraViewInfo(CameraViewInfo& outCameraViewInfo) const
{
	const GameObject* owner = GetGameObject();
	if (owner == nullptr) { return false; }

	const TransformComponent* transformComponent = owner->GetComponent<TransformComponent>();
	if (transformComponent == nullptr) { return false; }

	const Transform transform = transformComponent->GetWorldTransform();
	outCameraViewInfo.position = transform.position;
	outCameraViewInfo.rotation = transform.rotation;
	outCameraViewInfo.projectionMode = projectionMode;
	outCameraViewInfo.verticalFovDegrees = verticalFovDegrees;
	outCameraViewInfo.orthographicHeight = orthographicHeight;
	outCameraViewInfo.nearClipDistance = nearClipDistance;
	outCameraViewInfo.farClipDistance = farClipDistance;
	return true;
}
