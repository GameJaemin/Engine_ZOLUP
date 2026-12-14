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
	/** 천장 제한을 적용해 화면에 실제로 쓴 피치. */
	float GetPresentedPitch() const { return presentedPitch; }
	void ApplyRemoteLook(float yaw, float pitch)
	{
		view.yaw = targetYaw = yaw; view.pitch = targetPitch = pitch;
	}
	float GetYaw() const { return view.yaw; }
	/** Turns the view toward yaw over the normal look response, without a jump. */
	void TurnTo(float yaw) { targetYaw = yaw; }
	/** Face yaw at once (no easing): e.g. along a passage the player just left. */
	void SnapYaw(float yaw) { view.yaw = targetYaw = yaw; }
	const Vector3& GetPosition() const { return position; }
	float GetFov() const { return fov; }
	void SetFixedBlendSeconds(float seconds);
	/** The next return from a fixed shot to the orbit view (only that one) takes
	    this long and turns evenly with the move, e.g. leaving a crawl's exit shot. */
	void SetReleaseBlendSeconds(float seconds);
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
	float releaseBlendSeconds = 0.0f; // > 0: a slow, even return is under way
	float fixedArmLength = 0.0f;
	Vector3 fixedPosition;
	Vector3 fixedTarget; // what the fixed shot looks at
	Vector3 lastRequested; // a jump between requests is a cut
	EulerAngles fixedRotation;
	float fixedFov=65.0f;
	float lookIdle = 0.0f;
	/** 낮은 천장 아래에서 카메라가 팔 길이를 지킨 채 내려갈 수 있는 최대 피치(도, 부드럽게 따라감). */
	float ceilingPitch = 90.0f;
	/** 이번 프레임 실제로 쓴 피치. */
	float presentedPitch = 12.0f;
	Vector3 aim; // the arm's origin of the last Present: blends are pulled toward it
};
