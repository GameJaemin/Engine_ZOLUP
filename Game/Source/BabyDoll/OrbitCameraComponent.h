#pragma once

#include "GameplaySpace.h"

#include "Component/Component.h"
#include "Core/Math/EulerAngles.h"

class CameraComponent;
class CameraCeiling;

/** 마우스는 프레임 변위다. deltaTime을 곱하지 않고 목표 각도에 누적한다. */
class OrbitCameraComponent final : public Component
{
public:
	void Reset(const Vector3& target, float initialYaw, const PrototypeConfig& config);
	void Look(float mouseX, float mouseY, float deltaTime, const PrototypeConfig& config);
	/** 감도를 이미 곱한 각도(도)로 시야를 돌린다. 온라인에서는 참가자가 자기 감도로 계산한 각도를 두 PC가 똑같이 적용한다. */
	void LookDegrees(float yawDegrees, float pitchDegrees, float deltaTime, const PrototypeConfig& config);
	void Present(CameraComponent& camera, const Vector3& target, float speedRatio, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space, bool inspect);
	float GetPitch() const { return view.pitch; }
	void ApplyRemoteLook(float yaw, float pitch)
	{
		view.yaw = targetYaw = yaw; view.pitch = targetPitch = pitch;
	}
	float GetYaw() const { return view.yaw; }
	/** Turns the view toward yaw over the normal look response, without a jump. */
	void TurnTo(float yaw) { targetYaw = yaw; }
	const Vector3& GetPosition() const { return position; }
	float GetFov() const { return fov; }
	void SetFixedBlendSeconds(float seconds);
	float GetArmLength() const { return armLength; }
	/** Mouse left alone while walking: after the delay, turn back behind the
	    character and level the view (config.cameraRecenterDelay 0 = off). */
	void Recenter(float bodyYaw, bool moving, bool looked, float deltaTime, const PrototypeConfig& config);
	void BlendFixed(CameraComponent& camera, const std::optional<Vector3>& fixedPosition, const Vector3& target, float deltaTime, float fixedFov=65.0f, const GameplaySpace* space=nullptr, float framingHeight=0.0f);
	/** 카메라 팔을 막는 천장 표면(소유하지 않음). nullptr이면 천장 검사를 건너뛴다. */
	void SetCeiling(const CameraCeiling* value) { ceiling = value; }

private:
	const CameraCeiling* ceiling = nullptr;
	EulerAngles view{ 12.0f, 0.0f, 0.0f };
	float targetYaw = 0.0f;
	float targetPitch = 12.0f;
	Vector3 pivot;
	Vector3 position;
	float armLength = 430.0f;
	float fov = 80.0f;
	float runBlend = 0.0f;
	float fixedBlend = 0.0f;
	float fixedBlendSeconds = .5f;
	float fixedArmLength = 0.0f;
	Vector3 fixedPosition;
	EulerAngles fixedRotation;
	float fixedFov=65.0f;
	float lookIdle = 0.0f;
};
