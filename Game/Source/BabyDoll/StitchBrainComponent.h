#pragma once

#include "GameplaySpace.h"
#include "AgentMovement.h"
#include "HearingComponent.h"

#include "Component/Component.h"
#include <array>
#include <functional>

struct StitchObservation
{
	Vector3 playerPosition;
	bool hidden = false;
	bool breakableTable = false;
	bool inCrawl = false;
	bool onLadder = false;
	bool catchOccluded = false;
	// The player is safe from capture for now (e.g. reading the cargo card).
	// Stitch still chases; he only cannot catch.
	bool catchBlocked = false;
	float heartBPM = 72.0f;
	std::optional<SoundStimulus> sound;
	std::optional<int> playerFloor;
};

struct StitchSnapshot
{
	AgentMovement movement;
	Vector3 destination;
	StitchState state = StitchState::Patrol;
	StitchAction action = StitchAction::Moving;
	int patrolIndex = 0;
	float stateTime = 0.0f, actionTime = 0.0f, hiddenTime = 0.0f, unreachableTime = 0.0f;
	bool resumeAfterRoar = false;
	std::optional<SoundStimulus> deferredSound;
};

/** 판단과 이동 데이터만 소유한다. 모델/카메라/입력을 참조하지 않는다. */
class StitchBrainComponent final : public Component
{
public:
	// 잠긴 출구 구역 안에 순찰 목표를 두지 않는다. 창고와 전시홀은 북쪽 문으로 연결된다.
	static constexpr std::array<Vector3, 4> PatrolRoute{{ {-1450.0f, 0.0f, 1000.0f}, {-1450.0f, 0.0f, -800.0f}, {0.0f, 0.0f, 1000.0f}, {300.0f, 0.0f, -1000.0f} }};
	static constexpr std::array<Vector3, 4> UpperPatrolRoute{{ {1300.0f,640.0f,700.0f},{1850.0f,640.0f,700.0f},{1850.0f,640.0f,1450.0f},{1300.0f,640.0f,1450.0f} }};
	void Reset(const Vector3& spawn);
	// wait: seconds at each point for this route (PatrolRouteComponent); empty = rule patrolWait.
	void SetPatrolRoute(std::vector<Vector3> route, std::optional<float> wait = {}) { authoredPatrol=std::move(route);routeWait=wait;patrolIndex=0;if(state==StitchState::Patrol){destination=PatrolDestination();movement.InvalidatePath();} }
	void SetStartYaw(float yaw) { startYaw=yaw; }
	// Level knowledge stays outside the brain: the owner may turn the goal he
	// walks to into a reachable one (a no-entry room becomes its entrance).
	// The destination itself (what he heard / who he chases) is kept.
	void SetGoalFilter(std::function<Vector3(const Vector3&)> filter) { goalFilter=std::move(filter); movement.InvalidatePath(); }
	const std::vector<Vector3>& GetPatrolRoute(float height) const { return Route(height); }
	std::optional<float> GetPatrolWait() const { return routeWait; }
	/** 재시작은 저장 당시의 추격 기억 대신 안전한 위치에서 새 순찰을 시작한다. 적합한 바닥이 없으면 실패한다. */
	bool RestartPatrol(const Vector3& savedPosition, const Vector3& playerPosition, const PrototypeConfig& config, const GameplaySpace& space);
	void ChangeState(StitchState nextState);
	void Step(const StitchObservation& observation, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space);
	void Hold(float deltaTime, const PrototypeConfig& config, const GameplaySpace& space) { movement.Stop(deltaTime, config, space); caught = brokeTable = false; }
	StitchSnapshot Capture() const { return {movement,destination,state,action,patrolIndex,stateTime,actionTime,hiddenTime,unreachableTime,resumeAfterRoar,deferredSound}; }
	void Restore(const StitchSnapshot& value)
	{
		movement=value.movement; destination=value.destination; state=value.state; action=value.action;
		patrolIndex=value.patrolIndex; stateTime=value.stateTime; actionTime=value.actionTime;
		hiddenTime=value.hiddenTime; unreachableTime=value.unreachableTime; resumeAfterRoar=value.resumeAfterRoar;
		deferredSound=value.deferredSound; caught=brokeTable=false;
	}
	StitchState GetState() const { return state; }
	StitchAction GetAction() const { return action; }
	float GetActionTime() const { return actionTime; }
	const Vector3& GetPosition() const { return movement.GetPosition(); }
	const Vector3& GetDestination() const { return destination; }
	const std::vector<Vector3>& GetPath() const { return movement.GetPath(); }
	std::size_t GetPathIndex() const { return movement.GetPathIndex(); }
	float GetYaw() const { return movement.GetYaw(); }
	float GetSpeed() const { return movement.GetSpeed(); }
	float GetStateTime() const { return stateTime; }
	bool DidBreakTable() const { return brokeTable; }
	bool HasCaughtPlayer() const { return caught; }

private:
	void BeginAction(StitchAction nextAction);
	void Roar(bool resumeChase);

private:
	std::vector<Vector3> lowerPatrol{PatrolRoute.begin(),PatrolRoute.end()};
	std::vector<Vector3> upperPatrol{UpperPatrolRoute.begin(),UpperPatrolRoute.end()};
	std::optional<std::vector<Vector3>> authoredPatrol;
	std::optional<float> routeWait;
	float startYaw=180.0f;
	const std::vector<Vector3>& Route(float height) const { return authoredPatrol?*authoredPatrol:(height>=640.0f?upperPatrol:lowerPatrol); }
	Vector3 PatrolDestination() const { const auto& r=Route(movement.GetPosition().y); return r.empty()?movement.GetPosition():r[static_cast<std::size_t>(patrolIndex)%r.size()]; }
	StitchState state = StitchState::Patrol;
	StitchAction action = StitchAction::Moving;
	AgentMovement movement;
	Vector3 destination;
	int patrolIndex = 0;
	float stateTime = 0.0f;
	float actionTime = 0.0f;
	float hiddenTime = 0.0f;
	float unreachableTime = 0.0f;
	// After giving up on a doll he cannot reach, her sounds are ignored this
	// long so he really walks away (transient, not saved).
	float ignorePlayerTime = 0.0f;
	// Seconds standing short of a doll in plain sight he cannot reach. Not
	// reset by the chase/suspicious flips between her sounds (transient).
	float shortOfPlayerTime = 0.0f;
	// Seconds searching (Suspicious, walking) without getting anywhere: path
	// gone or standing still. At searchTimeout he counts as arrived (transient).
	float stuckSearchTime = 0.0f;
	bool resumeAfterRoar = false;
	bool brokeTable = false;
	bool caught = false;
	bool insideRoarRange = false;
	std::optional<SoundStimulus> deferredSound;
	std::function<Vector3(const Vector3&)> goalFilter;
};
