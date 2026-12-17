#include "PlayerMoveComponent.h"

void PlayerMoveComponent::Reset(const Vector3& spawn, int firstFoot)
{
	requiredFirstFoot = firstFoot == 0 || firstFoot == 1 ? firstFoot : -1;
	position = spawn;
	velocity = {};
	bodyYaw = actualSpeed = momentum = stateTime = 0.0f;
	sinceFoot = 10.0f;
	stepInterval = 0.6f;
	lastFoot = -1;
	mode = PlayerMode::Moving;
	mistakeCount = 0;
	mistakeFoot = -1;
	stumbleRemaining = 0.0f;
}

void PlayerMoveComponent::SetMode(PlayerMode newMode)
{
	mode = newMode;
	stepInterval = 0.6f;
	stateTime = 0.0f;
	velocity = {};
	actualSpeed = momentum = 0.0f;
	lastFoot = -1;
	sinceFoot = 10.0f;
	stumbleRemaining = 0.0f;
	mistakeCount = 0;
	mistakeFoot = -1;
}

void PlayerMoveComponent::Teleport(const Vector3& destination)
{
	position = destination;
	velocity = {};
	actualSpeed = 0.0f;
}

void PlayerMoveComponent::Step(const PrototypeCommand& command, float viewYaw, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space, bool freeMove)
{
	mistakeCount = 0;
	mistakeFoot = -1;
	stumbleRemaining = (std::max)(0.0f, stumbleRemaining - deltaTime);
	stateTime += deltaTime;
	sinceFoot += deltaTime;
	if (mode == PlayerMode::Fallen && stateTime >= config.fallenTime) { SetMode(PlayerMode::Moving); }
	if (mode != PlayerMode::Moving) { actualSpeed = 0.0f; return; }
	Vector3 direction = PrototypeMath::Direction(viewYaw);
	float targetSpeed = 0.0f;
	if (freeMove)
	{
		direction = direction * command.forward + PrototypeMath::Direction(viewYaw + 90.0f) * command.right;
		const float length = PrototypeMath::Length(direction);
		if (length > 0.001f) { direction = direction / length; targetSpeed = command.run ? config.maxSpeed : 200.0f; }
	}
	else
	{
		for (int foot : command.feet)
		{
			// 걷는 도중에는 박자 콤보만 끊는다. 완전히 멈추면(아래) 발 순서를 초기화한다.
			// v5 4.8: the first step after start/restart is the one lit button. The other
			// key does nothing (no stumble, no mistake sound) until that step is taken.
			if (lastFoot < 0 && requiredFirstFoot >= 0 && foot != requiredFirstFoot) { continue; }
			const bool freshRhythm = sinceFoot > config.rhythmWindow;
			if (freshRhythm) { momentum = 0.0f; }
			if (foot == lastFoot)
			{
				++mistakeCount;
				mistakeFoot = foot;
				stumbleRemaining = config.stumbleTime;
				momentum = 0.0f;
				sinceFoot = 0.0f;
				continue;
			}
			stumbleRemaining = 0.0f;
			if(lastFoot>=0&&!freshRhythm) {stepInterval=std::clamp(sinceFoot,config.fastInterval,config.rhythmWindow);}
			const float quality = lastFoot < 0 || freshRhythm ? 0.65f : std::clamp(config.fastInterval / (std::max)(sinceFoot, config.fastInterval), 0.2f, 1.0f);
			momentum = std::clamp(momentum + config.fastInterval / config.accelerationTime * quality, 0.0f, 1.0f);
			lastFoot = foot;
			requiredFirstFoot = -1;
			sinceFoot = 0.0f;
			++stepCount;
		}
		// 발 하나는 stepMoveTime 동안만 몸을 민다. 다음 발이 그 안에 오면 끊김 없이 이어 걷고,
		// 늦게 오면 한 걸음 뒤 멈춘다(누를 때마다 한 발씩).
		const float movementWindow=(std::min)({config.rhythmWindow,(std::max)(config.fastInterval*1.35f,stepInterval*1.2f),config.stepMoveTime});
		if (sinceFoot > movementWindow) { momentum = (std::max)(0.0f, momentum - config.momentumDecay * deltaTime); }
		targetSpeed = sinceFoot<=movementWindow ? momentum * config.maxSpeed : 0.0f;
		// 교대 입력이 이어지는 동안에는 가속 운동량과 별개로 기본 보행을 보장한다.
		// 입력이 끊기면 하한을 해제하고 기존 감속/속도 보간으로 멈춘다.
		if (lastFoot >= 0 && sinceFoot <= movementWindow)
		{
			targetSpeed = (std::max)(targetSpeed, (std::min)(config.minimumWalkSpeed, config.maxSpeed));
		}
		if (IsStumbling()) { targetSpeed = (std::min)(config.stumbleMashSpeed, config.maxSpeed); }
	}
	// 조향은 현재 시야를 따르고 속도만 보간해 회전에 이중 지연을 주지 않는다.
	const float speed=PrototypeMath::Length(velocity);
	velocity = direction*(speed+(targetSpeed-speed)*PrototypeMath::Response(targetSpeed>0.0f?18.0f:20.0f,deltaTime));
	// 이동속도가 0이 되면 멈춘 것으로 보고 이동키 누르는 순서를 초기화한다.
	// 다음 걸음은 어느 발로 시작해도 실수가 아니다. 시작·재시작의 첫 발 규칙(requiredFirstFoot)은
	// 아직 첫 걸음을 하지 않았으므로(lastFoot < 0) 건드리지 않는다.
	if (!freeMove && lastFoot >= 0 && sinceFoot > config.stepMoveTime && !IsStumbling() && PrototypeMath::Length(velocity) < 1.0f)
	{
		velocity = {};
		ResetFootOrder();
	}
	const Vector3 before = position;
	position = space.Move(position, velocity * deltaTime, config.playerRadius, config.playerHeight);
	actualSpeed = PrototypeMath::Distance(before, position) / deltaTime;
	// QA 1F-22: 막혀서 실제로 움직이지 못한 만큼은 속도·운동량으로 쌓지 않는다. 쌓아 두면 빠져나오는
	// 순간 최대 속도로 튀어 나간다. 기본 보행 속도 하한은 남겨 발소리·유리 판정(시도 속도)은 유지한다.
	if (const float attempted = PrototypeMath::Length(velocity); attempted > 1.0f && actualSpeed < attempted * 0.5f)
	{
		const float kept = (std::min)(attempted, (std::max)(actualSpeed, (std::min)(config.minimumWalkSpeed, config.maxSpeed)));
		velocity = velocity * (kept / attempted);
		if (config.maxSpeed > 0.0f) { momentum = (std::min)(momentum, kept / config.maxSpeed); }
	}
	if (actualSpeed > 2.0f)
	{
		const Vector3 movement = position - before;
		const float targetYaw = std::atan2(movement.x, movement.z) * 57.2957795f;
		bodyYaw = PrototypeMath::ApproachAngle(bodyYaw, targetYaw, PrototypeMath::Response(14.0f, deltaTime));
	}
}
