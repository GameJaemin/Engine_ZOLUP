#include "StitchBrainComponent.h"

bool StitchBrainComponent::RestartPatrol(const Vector3& savedPosition, const Vector3& playerPosition, const PrototypeConfig& config, const GameplaySpace& space)
{
	// 최소 2초의 이동 여유와 심박 공포 반경을 확보한다. 충돌/바닥 검사를 통과한 위치만 사용한다.
	const float clearance = (std::max)(config.heartFearRadius, config.catchDistance + config.chaseSpeed * 2.0f);
	const auto valid = [&](const Vector3& point)
	{
		const auto ground = space.GroundHeight(point, point.y);
		return ground && std::abs(*ground-point.y)<1.0f && space.IsFree(point,72.0f,296.0f)
			&& PrototypeMath::Distance(point,playerPosition)>=clearance;
	};
	std::optional<Vector3> spawn;
	if (valid(savedPosition)) { spawn=savedPosition; }
	else
	{
		const auto choose = [&](const auto& route)
		{
			for (const auto& point : route)
			{
				if (valid(point) && (!spawn || PrototypeMath::Distance(point,playerPosition)>PrototypeMath::Distance(*spawn,playerPosition))) {spawn=point;}
			}
		};
		// 가능하면 저장 당시 층의 순찰 지점을 사용한다.
		if (savedPosition.y>=640.0f) { choose(Route(640.0f)); } else { choose(Route(0.0f)); }
		if (!spawn) { choose(Route(0.0f)); choose(Route(640.0f)); }
	}
	if (!spawn) { return false; }
	Reset(*spawn);
	if (spawn->y>=640.0f) { destination=PatrolDestination(); }
	return true;
}

void StitchBrainComponent::Reset(const Vector3& spawn)
{
	movement.Reset(spawn, startYaw);
	patrolIndex=0;
	destination = PatrolDestination();
	state = StitchState::Patrol;
	action = StitchAction::Moving;
	stateTime = actionTime = hiddenTime = unreachableTime = 0.0f;
	patrolIndex = 0;
	resumeAfterRoar = brokeTable = caught = false;
	insideRoarRange = false;
	deferredSound.reset();
}

void StitchBrainComponent::BeginAction(StitchAction nextAction)
{
	action = nextAction;
	actionTime = 0.0f;
}

void StitchBrainComponent::ChangeState(StitchState nextState)
{
	if (state == nextState) { return; }
	// 이전 상태의 경로와 관찰 타이머를 폐기하고 새 상태의 진입 조건을 설정한다.
	movement.InvalidatePath();
	hiddenTime = unreachableTime = stateTime = 0.0f;
	state = nextState;
	BeginAction(StitchAction::Moving);
	if (state == StitchState::Patrol) { destination = PatrolDestination(); }
}

void StitchBrainComponent::Roar(bool resumeChase)
{
	resumeAfterRoar = resumeChase;
	BeginAction(StitchAction::Roaring);
}

void StitchBrainComponent::Step(const StitchObservation& observation, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space)
{
	brokeTable = caught = false;
	stateTime += deltaTime;
	actionTime += deltaTime;
	const float playerDistance = PrototypeMath::Distance(movement.GetPosition(), observation.playerPosition);
	const int playerFloor = observation.playerFloor.value_or(config.FloorAt(observation.playerPosition.y));
	const int ownFloor = config.FloorAt(movement.GetPosition().y);
	const bool sameFloor = playerFloor == ownFloor;
	const bool inRoarRange = sameFloor && config.approachRoarDistance > 0.0f && playerDistance <= config.approachRoarDistance;
	if (inRoarRange && !insideRoarRange && action != StitchAction::Roaring && action != StitchAction::Smashing)
	{
		Roar(state == StitchState::Chase);
	}
	insideRoarRange = inRoarRange;
	if(!sameFloor && state!=StitchState::Patrol && (action==StitchAction::Waiting||action==StitchAction::Listening||action==StitchAction::Looking)) {BeginAction(StitchAction::Moving);}
	if (state == StitchState::Chase && action != StitchAction::Roaring && (observation.inCrawl || (!sameFloor && observation.onLadder)))
	{
		ChangeState(StitchState::Patrol);
		Roar(false);
	}
	if (!observation.hidden) { hiddenTime = unreachableTime = 0.0f; }
	if ((action == StitchAction::Smashing || action == StitchAction::Roaring) && observation.sound
		&& !(state == StitchState::Suspicious && observation.hidden && observation.sound->kind == SoundKind::Heart))
	{
		const auto& sound = *observation.sound;
		if (!deferredSound || HearingComponent::Rank(sound, config.v4Rules) > HearingComponent::Rank(*deferredSound, config.v4Rules) || (HearingComponent::Rank(sound, config.v4Rules) == HearingComponent::Rank(*deferredSound, config.v4Rules) && sound.sequence >= deferredSound->sequence)) { deferredSound = sound; }
	}
	if (action == StitchAction::Smashing)
	{
		movement.Stop(deltaTime, config, space);
		if (actionTime >= config.smashTime) { brokeTable = true; Roar(true); }
		return;
	}
	if (action == StitchAction::Roaring)
	{
		movement.Stop(deltaTime, config, space);
		if (actionTime >= config.roarTime)
		{
			if (resumeAfterRoar) { ChangeState(StitchState::Chase); BeginAction(StitchAction::Moving); }
			else { ChangeState(StitchState::Patrol); BeginAction(StitchAction::Moving); }
		}
		else { return; }
	}
	std::optional<SoundStimulus> heard = observation.sound;
	if (deferredSound)
	{
		if (!heard || HearingComponent::Rank(*deferredSound, config.v4Rules) > HearingComponent::Rank(*heard, config.v4Rules) || (HearingComponent::Rank(*deferredSound, config.v4Rules) == HearingComponent::Rank(*heard, config.v4Rules) && deferredSound->sequence > heard->sequence)) { heard = deferredSound; }
		deferredSound.reset();
	}
	if(observation.inCrawl&&heard&&heard->player) {heard.reset();}
	if (heard)
	{
		const SoundStimulus& sound = *heard;
		const bool protectedHeartbeat = observation.hidden && sound.kind == SoundKind::Heart;
		if (!(protectedHeartbeat && state == StitchState::Suspicious))
		{
			const bool chase = sound.reaction ? *sound.reaction == StitchState::Chase : sound.player && !(sound.kind == SoundKind::Mistake && PrototypeMath::Distance(movement.GetPosition(), sound.position) > config.chaseStartDistance);
			if (chase) { ChangeState(StitchState::Chase); }
			else if (state != StitchState::Chase || (config.v4Rules && sound.kind == SoundKind::Lure)) { ChangeState(StitchState::Suspicious); }
			destination = sound.position;
			if(observation.hidden&&!observation.inCrawl)
			{
				const auto ground=space.GroundHeight(sound.position, config.floorHeights[playerFloor]);
				if(ground) {destination.y=*ground;}
			}
			if (action != StitchAction::Moving) { BeginAction(StitchAction::Moving); }
		}
	}
	else if (state == StitchState::Chase && !observation.hidden) { ChangeState(StitchState::Suspicious); }
	if (state == StitchState::Chase && observation.hidden && sameFloor)
	{
		hiddenTime = playerDistance <= config.hideSuspicionRadius ? hiddenTime + deltaTime : 0.0f;
		const bool reached = movement.HasArrived();
		unreachableTime = reached ? unreachableTime + deltaTime : 0.0f;
		if (hiddenTime >= config.hideSuspicionTime || unreachableTime >= config.searchTimeout)
		{
			if (observation.breakableTable && hiddenTime >= config.hideSuspicionTime) { movement.Stop(deltaTime, config, space); BeginAction(StitchAction::Smashing); return; }
			ChangeState(StitchState::Suspicious);
			BeginAction(StitchAction::Listening);
		}
	}
	// 숨기는 이미 들은 소리를 지우지 않는다. 목적지 조사 후에만 심박으로 수색 종료를 판단한다.
	if (state == StitchState::Suspicious && observation.hidden && action != StitchAction::Moving)
	{
		if (observation.heartBPM < config.heartAudible) { ChangeState(StitchState::Patrol); }
		else { movement.Stop(deltaTime, config, space); BeginAction(StitchAction::Listening); return; }
	}
	if (action == StitchAction::Moving)
	{
		if (!sameFloor && state != StitchState::Patrol && !config.v4Rules) { destination = observation.playerPosition; }
		else if (state == StitchState::Patrol && ownFloor == 1 && !config.v4Rules)
		{
			destination = PatrolDestination();
		}
		float targetSpeed = state == StitchState::Patrol ? config.patrolSpeed : config.chaseSpeed;
		if (state == StitchState::Suspicious && playerDistance > 500.0f) { targetSpeed = config.suspiciousSpeed; }
		GameplaySpace floorSpace = space;
		if (config.v4Rules)
		{
			std::erase_if(floorSpace.groundPatches, [&](const GroundPatch& patch) { return patch.steps > 0 || std::abs(patch.startHeight - config.floorHeights[ownFloor]) > 1; });
			floorSpace.baseGroundEnabled = false;
			floorSpace.additionalGroundFloors.clear();
			if (floorSpace.navigationCell <= 20 && !floorSpace.groundPatches.empty()) {
				float x=0,z=0;
				for(const auto &patch:floorSpace.groundPatches) {
					x=(std::max)(x,(std::max)(std::abs(patch.minimum.x),std::abs(patch.maximum.x)));
					z=(std::max)(z,(std::max)(std::abs(patch.minimum.z),std::abs(patch.maximum.z)));
				}
				const float margin=2*floorSpace.navigationCell+config.monsterRadius;
				floorSpace.halfWidth=(std::min)(floorSpace.halfWidth,x+margin);
				floorSpace.halfDepth=(std::min)(floorSpace.halfDepth,z+margin);
			}

		}
		movement.Step(destination, targetSpeed, deltaTime, config, config.v4Rules ? floorSpace : space);
		const bool arrived = movement.HasArrived();
		if (arrived)
		{
			if (state == StitchState::Patrol) { BeginAction(StitchAction::Waiting); }
			else if (state == StitchState::Suspicious) { BeginAction(StitchAction::Listening); }
		}
	}
	else
	{
		movement.Stop(deltaTime, config, space);
		if (action == StitchAction::Waiting && actionTime >= config.patrolWait)
		{
			patrolIndex = (patrolIndex + 1) % static_cast<int>((std::max)(std::size_t{1},Route(movement.GetPosition().y).size()));
			destination = PatrolDestination();
			movement.InvalidatePath();
			BeginAction(StitchAction::Moving);
		}
		else if (action == StitchAction::Listening && actionTime >= config.listenTime) { BeginAction(StitchAction::Looking); }
		else if (action == StitchAction::Looking && actionTime >= config.lookTime) { Roar(false); }
	}
	if (sameFloor && !observation.hidden && playerDistance <= config.catchDistance)
	{
		const Vector3 ray = observation.playerPosition - movement.GetPosition();
		const float length = ray.Length();
		const bool blocked = config.v4Rules && length > 1 && space.CameraDistance(movement.GetPosition() + Vector3{0, 60, 0}, ray / length, length, 0) < length - 1;
		caught = !blocked && !(config.v4Rules && observation.catchOccluded);
	}
}
