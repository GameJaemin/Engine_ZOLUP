#pragma once

#include "PrototypeTypes.h"
#include "Component/Component.h"
#include "ObjectID.h"
#include "Core/Math/Transform.h"

#include <array>
class TransformComponent;

/** 표현만 담당한다. 이동/충돌/AI를 수정하지 않고 이 컴포넌트와 외형을 교체할 수 있다. */
class VoxelDollComponent final : public Component
{
public:
	bool Initialize();
	void Reset(const Vector3& position, bool playWakePose = true);
	void BeginPlay() override;
	void EndPlay() override;
	void RestoreAuthoredPose();
	bool IsBound() const;
	const TransformComponent* GetBody() const { return GetPart(0); }
	const TransformComponent* GetHead() const { return GetPart(1); }
	const TransformComponent* GetLeftArm() const { return GetPart(2); }
	const TransformComponent* GetRightArm() const { return GetPart(3); }
	const TransformComponent* GetLeftLeg() const { return GetPart(4); }
	const TransformComponent* GetRightLeg() const { return GetPart(5); }
	void SetBody(const TransformComponent* v) { SetPart(0,v); }
	void SetHead(const TransformComponent* v) { SetPart(1,v); }
	void SetLeftArm(const TransformComponent* v) { SetPart(2,v); }
	void SetRightArm(const TransformComponent* v) { SetPart(3,v); }
	void SetLeftLeg(const TransformComponent* v) { SetPart(4,v); }
	void SetRightLeg(const TransformComponent* v) { SetPart(5,v); }
	void Present(const Vector3& position, float speed, float bodyYaw, float viewYaw, PlayerMode mode,
		float deltaTime, const PrototypeConfig& config, float fear = 0.0f, int lastFoot = -1, bool crawlConstrained = false, float stumble = 0.0f);
	void UseHand(int hand) { actionHand=hand; actionTime=0.45f; }
	GameObject* GetHandAnchor(int hand);
	float GetPhase() const { return phase; }

private:
	const TransformComponent* GetPart(std::size_t index) const;
	void SetPart(std::size_t index,const TransformComponent* value);
	void CaptureAuthoredPose();
	Transform authoredRoot;
	std::array<Transform,6> authoredParts{};
	std::array<bool,6> authoredPartValid{};
	bool authoredPoseCaptured=false;
	std::array<ObjectID, 6> parts{};
	Vector3 previousPosition;
	float phase = 0.0f;
	float elapsed = 0.0f;
	float movement = 0.0f;
	float crouch = 0.0f;
	float fall = 0.0f;
	float lean = 0.0f;
	float previousYaw = 0.0f;
	bool initializedPosition = false;
	int previousFoot=-1, actionHand=1;
	float stepPulse=0.0f, actionTime=0.0f, wakeTime=0.0f;
	float crawlAmount=0.0f;
};
