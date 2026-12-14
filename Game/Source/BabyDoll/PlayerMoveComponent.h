#pragma once

#include "GameplaySpace.h"

#include "Component/Component.h"

/** 자동 Tick은 사용하지 않는다. 세션이 입력 -> 이동 -> 심박 순서로 Step을 호출한다. */
class PlayerMoveComponent final : public Component
{
public:
	/** firstFoot: v5 4.8 — at start/restart only that foot (0 = S left, 1 = . right) may take the first step; -1 = either. */
	void Reset(const Vector3& spawn, int firstFoot = -1);
	/** v5 4.8: start/restart — only this foot may take the first step (0 = S, 1 = .). */
	void RequireFirstFoot(int foot) { lastFoot = -1; sinceFoot = 10.0f; requiredFirstFoot = foot == 0 || foot == 1 ? foot : -1; }
	/** Off in automated test runs so scripted feet stay deterministic. */
	inline static bool randomFirstFoot = true;
	/** The foot the next step must use, or -1 when either works (first step with no rule). */
	int GetNextFoot() const { return lastFoot >= 0 ? 1 - lastFoot : requiredFirstFoot; }
	void Step(const PrototypeCommand& command, float viewYaw, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space, bool freeMove);
	void SetMode(PlayerMode newMode);
	void Teleport(const Vector3& destination);
	/** Moves the body without stopping it (belt riding): velocity and momentum carry on. speed drives animation and footsteps. */
	void Place(const Vector3& destination, float speed) { position = destination; actualSpeed = speed; }
	const Vector3& GetVelocity() const { return velocity; }
	PlayerMode GetMode() const { return mode; }
	const Vector3& GetPosition() const { return position; }
	float GetSpeed() const { return actualSpeed; }
	float GetAttemptedSpeed() const { return PrototypeMath::Length(velocity); }
	float GetYaw() const { return bodyYaw; }
	void SetYaw(float yaw) { if(std::isfinite(yaw)) {bodyYaw=std::remainder(yaw,360.0f);} }
	float GetMomentum() const { return momentum; }
	int GetLastFoot() const { return lastFoot; }
	/** 받아들인 발 입력 수. 표시 쪽이 새 걸음을 세는 데만 쓴다(저장·동기화하지 않는다). */
	int GetStepCount() const { return stepCount; }
	void ApplyRemote(const Vector3& value, float yaw, PlayerMode state, float speed, int foot, bool stumbling)
	{
		position = value; bodyYaw = yaw; mode = state; actualSpeed = speed; velocity = PrototypeMath::Direction(yaw) * speed; if (foot >= 0 && foot != lastFoot) { ++stepCount; } lastFoot = foot; stumbleRemaining = stumbling ? 1.0f : 0.0f;
	}
	void RestoreFoot(int foot) { if (foot >= -1 && foot <= 1) { lastFoot = foot; sinceFoot = 10.0f; } }
	/** 이동키 순서를 초기화한다. 다음 걸음은 어느 발로 시작해도 된다(멈춤·줍기·상호작용 동작 뒤). */
	void ResetFootOrder() { lastFoot = -1; requiredFirstFoot = -1; sinceFoot = 10.0f; momentum = 0.0f; stumbleRemaining = 0.0f; }
	bool HasMistake() const { return mistakeCount > 0; }
	int GetMistakeCount() const { return mistakeCount; }
	int GetMistakeFoot() const { return mistakeFoot; }
	bool IsStumbling() const { return stumbleRemaining > 0.0f; }

private:
	Vector3 position;
	Vector3 velocity;
	PlayerMode mode = PlayerMode::Moving;
	float bodyYaw = 0.0f;
	float actualSpeed = 0.0f;
	float momentum = 0.0f;
	float sinceFoot = 10.0f;
	float stepInterval = 0.6f;
	float stateTime = 0.0f;
	int lastFoot = -1;
	int requiredFirstFoot = -1;
	int stepCount = 0;
	int mistakeCount = 0;
	int mistakeFoot = -1;
	float stumbleRemaining = 0.0f;
};
