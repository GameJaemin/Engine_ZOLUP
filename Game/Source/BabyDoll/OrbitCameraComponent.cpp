#include "OrbitCameraComponent.h"

#include "CameraCeiling.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"

void OrbitCameraComponent::Reset(const Vector3& target, float initialYaw, const PrototypeConfig& config)
{
	view = { 12.0f, initialYaw, 0.0f };
	targetYaw = initialYaw;
	targetPitch = 12.0f;
	pivot = target;
	armLength = config.cameraDistance;
	fov = config.cameraFov;
	runBlend = 0.0f;
	fixedBlend = 0.0f;
	fixedArmLength = 0.0f;
}

void OrbitCameraComponent::SetFixedBlendSeconds(float seconds){if(std::isfinite(seconds)&&seconds>0)fixedBlendSeconds=seconds;}
void OrbitCameraComponent::SetReleaseBlendSeconds(float seconds){if(std::isfinite(seconds)&&seconds>0&&fixedBlend>0.0f)releaseBlendSeconds=seconds;}
void OrbitCameraComponent::BlendFixed(CameraComponent& camera, const std::optional<Vector3>& requested, const Vector3& target, float deltaTime, float requestedFov, const GameplaySpace* space, float framingHeight)
{
	bool cutNow = false;
	if (requested)
	{
		// A cut (another shot, e.g. a crawl's exit shot): the arm takes its new
		// length at once instead of growing from the old one and swinging round.
		const bool cut = fixedBlend > 0.0f && PrototypeMath::Distance(*requested, lastRequested) > 100.0f;
		lastRequested = *requested;
		cutNow = cut;
		fixedTarget = target;
		fixedPosition = *requested;
		if (space)
		{
			const Vector3 offset=*requested-target;
			const float length=PrototypeMath::Length(offset);
			if (length>0.01f)
			{
				const Vector3 direction=offset/length;
				float available=space->CameraDistance(target,direction,length,18.0f);
				if (ceiling) { available=ceiling->Clip(target,direction,available,18.0f); }
				// 바닥/벽 앞에서는 즉시 당기고, 시야가 다시 열리면 부드럽게 원래 거리로 돌아간다.
				fixedArmLength=fixedBlend<=0.0f||cut||available<fixedArmLength?available:
					fixedArmLength+(available-fixedArmLength)*PrototypeMath::Response(5.0f,deltaTime);
				fixedPosition=target+direction*fixedArmLength;
			}
		}
		fixedFov=requestedFov;
		if (framingHeight>0.0f)
		{
			// 사다리 개구부에서 카메라가 당겨져도 몸이 잘리지 않도록 화각을 확보한다.
			const float fitted=2.0f*std::atan2(framingHeight*0.5f,(std::max)(1.0f,PrototypeMath::Length(target-fixedPosition)))*57.2957795f;
			fixedFov=(std::max)(requestedFov,(std::min)(110.0f,fitted));
		}
		const Vector3 direction = target - fixedPosition;
		fixedRotation = { std::atan2(-direction.y, (std::max)(1.0f, PrototypeMath::Distance(target, fixedPosition))) * 57.2957795f,
			std::atan2(direction.x, direction.z) * 57.2957795f, 0.0f };
	}
	// A cut is a cut: no half-way picture between two fixed shots.
	if (requested && cutNow) { fixedBlend = 1.0f; }
	if (requested) { releaseBlendSeconds = 0.0f; }
	const bool slowRelease = !requested && releaseBlendSeconds > 0.0f;
	fixedBlend = std::clamp(fixedBlend + (requested ? 1.0f : -1.0f) * deltaTime / (slowRelease ? releaseBlendSeconds : fixedBlendSeconds), 0.0f, 1.0f);
	if (fixedBlend <= 0.0f) { releaseBlendSeconds = 0.0f; }
	const float blend = fixedBlend * fixedBlend * (3.0f - 2.0f * fixedBlend);
	if (blend <= 0.0f) { return; }
	TransformComponent* transform = camera.GetGameObject()->GetComponent<TransformComponent>();
	Vector3 blended = Vector3::Lerp(position, fixedPosition, blend);
	if (space && blend < 1.0f)
	{
		// Between the two shots the straight blend can cut behind a wall or cabinet
		// (leaving a crawl passage: from behind the entry mouth to behind the player
		// on the exit side). Keep it on an arm from the player that nothing crosses.
		const Vector3 from = requested ? target : aim;
		const Vector3 offset = blended - from;
		const float length = PrototypeMath::Length(offset);
		if (length > 0.01f)
		{
			const Vector3 direction = offset / length;
			float available = space->CameraDistance(from, direction, length, 18.0f);
			if (ceiling) { available = ceiling->Clip(from, direction, available, 18.0f); }
			if (available < length) { blended = from + direction * (std::max)(0.0f, available); }
		}
	}
	transform->SetPosition(blended);
	if (blend < 1.0f)
	{
		// Between the shots look at what both look at (the orbit at its arm's origin,
		// the fixed shot at its target): blending the angles alone tilts the view
		// off the player while the position is still moving.
		// The arm may be pulled in close above a low (crawling) player: turn to the
		// fixed shot's target early so the player stays in the picture.
		// The orbit side looks along its own view (a point well ahead of the orbit
		// camera; its arm origin may be right next to a pulled-in camera).
		const float yaw = view.yaw * 0.01745329252f, pitch = view.pitch * 0.01745329252f;
		const Vector3 orbitLook = position + Vector3{ std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch) } * 300.0f;
		// A slow release (leaving a crawl's exit shot) turns with the move all the
		// way, instead of holding on the fixed target and swinging round at the end.
		const Vector3 look = Vector3::Lerp(orbitLook, fixedTarget, slowRelease ? blend : (std::min)(1.0f, blend * 4.0f)) - blended;
		const float flat = std::hypot(look.x, look.z);
		if (PrototypeMath::Length(look) > 1.0f)
		{
			transform->SetRotation({ std::atan2(-look.y, (std::max)(flat, 0.001f)) * 57.2957795f, std::atan2(look.x, look.z) * 57.2957795f, 0.0f });
		}
		else
		{
			transform->SetRotation({view.pitch+(fixedRotation.pitch-view.pitch)*blend,PrototypeMath::ApproachAngle(view.yaw,fixedRotation.yaw,blend),0.0f});
		}
	}
	else
	{
		transform->SetRotation({fixedRotation.pitch, fixedRotation.yaw, 0.0f});
	}
	camera.SetVerticalFovDegrees(fov+(fixedFov-fov)*blend);
}

void OrbitCameraComponent::Look(float mouseX, float mouseY, float deltaTime, const PrototypeConfig& config)
{
	const float pitchSign = config.invertMouseY ? -1.0f : 1.0f;
	LookDegrees(mouseX * config.mouseSensitivity, mouseY * pitchSign * config.mouseSensitivity, deltaTime, config);
}

void OrbitCameraComponent::LookDegrees(float yawDegrees, float pitchDegrees, float deltaTime, const PrototypeConfig& config)
{
	targetYaw = std::remainder(targetYaw + yawDegrees, 360.0f);
	targetPitch = std::clamp(targetPitch + pitchDegrees, config.cameraPitchMin, config.cameraPitchMax);
	view.yaw = PrototypeMath::ApproachAngle(view.yaw, targetYaw, PrototypeMath::Response(config.cameraLookResponse, deltaTime));
	view.pitch += (targetPitch - view.pitch) * PrototypeMath::Response(config.cameraLookResponse, deltaTime);
}

void OrbitCameraComponent::Recenter(float bodyYaw, bool moving, bool looked, float deltaTime, const PrototypeConfig& config)
{
	if (looked || config.cameraRecenterDelay <= 0.0f) { lookIdle = 0.0f; return; }
	lookIdle += deltaTime;
	if (!moving || lookIdle < config.cameraRecenterDelay) { return; }
	const float turn = PrototypeMath::Response(config.cameraRecenterSpeed, deltaTime);
	// Only when walking roughly away from the camera: turning toward a sideways
	// walk would also turn the walk (movement follows the view) into a circle.
	if (std::abs(std::remainder(bodyYaw - targetYaw, 360.0f)) < 60.0f) { targetYaw = PrototypeMath::ApproachAngle(targetYaw, bodyYaw, turn); }
	targetPitch += (std::clamp(12.0f, config.cameraPitchMin, config.cameraPitchMax) - targetPitch) * turn;
	view.yaw = PrototypeMath::ApproachAngle(view.yaw, targetYaw, PrototypeMath::Response(config.cameraLookResponse, deltaTime));
	view.pitch += (targetPitch - view.pitch) * PrototypeMath::Response(config.cameraLookResponse, deltaTime);
}

void OrbitCameraComponent::Present(CameraComponent& camera, const Vector3& target, float speedRatio, float deltaTime, const PrototypeConfig& config, const GameplaySpace& space, bool inspect)
{
	const float follow = PrototypeMath::Response(config.cameraFollow, deltaTime);
	pivot = Vector3::Lerp(pivot, target, follow);
	const Vector3 lag = pivot - target;
	const float lagLength = PrototypeMath::Length(lag);
	if (lagLength > config.cameraMaxLag) { pivot = target + lag * (config.cameraMaxLag / lagLength); }
	// 기본 보행에서는 화각을 유지하고 달리기 구간에서만 구도를 넓힌다.
	float runTarget = std::clamp((speedRatio * config.maxSpeed - 300.0f) / (std::max)(1.0f, config.maxSpeed - 300.0f), 0.0f, 1.0f);
	runTarget = runTarget * runTarget * (3.0f - 2.0f * runTarget);
	runBlend += (runTarget - runBlend) * PrototypeMath::Response(6.0f, deltaTime);
	const Vector3 shoulderDirection = PrototypeMath::Direction(view.yaw + 90.0f);
	const float shoulderLength = inspect ? 0.0f : space.CameraDistance(pivot, shoulderDirection, config.cameraShoulder, config.cameraCollisionRadius, std::nullopt, config.cameraIgnoreThinObstacles);
	const Vector3 shoulder = shoulderDirection * shoulderLength;
	const Vector3 origin = pivot + shoulder + Vector3{0, config.cameraVerticalOffset, 0};
	aim = origin;
	const float desiredLength = inspect ? 780.0f : config.cameraDistance + (config.runningCameraDistance - config.cameraDistance) * runBlend;
	// 근평면 모서리가 벽을 뚫지 않도록 구체 반경을 근평면 모서리까지의 거리보다 크게 잡는다.
	const float tanVertical = std::tan(fov * 0.5f * 0.01745329252f);
	const float tanHorizontal = tanVertical * 16.0f / 9.0f;
	const float nearReach = camera.GetNearClipDistance() * std::sqrt(1.0f + tanVertical * tanVertical + tanHorizontal * tanHorizontal);
	const float radius = (std::max)(config.cameraCollisionRadius, nearReach + 2.0f);
	// 낮은 천장 아래(실내)에서는 팔을 천장에 잘라 머리 뒤로 붙이지 않고, 팔 길이를 지킨 채
	// 천장 아래로 들어가는 피치까지만 내려다본다. 천장 높이가 바뀌면 부드럽게 따라간다.
	float pitchLimit = 90.0f;
	if (ceiling && !inspect)
	{
		const float room = ceiling->Clip(origin, Vector3{ 0, 1, 0 }, desiredLength, radius);
		if (room < desiredLength) { pitchLimit = std::asin(std::clamp(room / desiredLength, 0.0f, 1.0f)) * 57.29577951f; }
	}
	ceilingPitch += (pitchLimit - ceilingPitch) * PrototypeMath::Response(6.0f, deltaTime);
	presentedPitch = (std::min)(view.pitch, (std::max)(config.cameraPitchMin, ceilingPitch));
	const float yaw = view.yaw * 0.01745329252f;
	const float pitch = presentedPitch * 0.01745329252f;
	const Vector3 backward{ -std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch) };
	float available = space.CameraDistance(origin, backward, desiredLength, radius, std::nullopt, config.cameraIgnoreThinObstacles);
	if (ceiling) { available = ceiling->Clip(origin, backward, available, radius); }
	// 바닥도 카메라 구체 반경만큼 여유를 둔다. 층마다 바닥 높이가 달라서 플레이어 발밑 바닥을 기준으로 한다.
	if (backward.y < -0.0001f)
	{
		float floorY = 0.0f;
		if (!inspect)
		{
			const float feet = target.y - config.cameraAimHeight;
			floorY = space.GroundHeight({ pivot.x, feet, pivot.z }, feet).value_or(feet);
		}
		available = (std::min)(available, (origin.y - (floorY + radius + 2.0f)) / -backward.y);
	}
	available = (std::max)(0.0f, available);
	armLength = available < armLength ? available : armLength + (available - armLength) * PrototypeMath::Response(5.0f, deltaTime);
	position = origin + backward * armLength;
	TransformComponent* transform = camera.GetGameObject()->GetComponent<TransformComponent>();
	transform->SetPosition(position);
	EulerAngles presented = view;
	presented.pitch = presentedPitch;
	transform->SetRotation(presented);
	const float desiredFov = inspect ? 62.0f : config.cameraFov + (config.runningCameraFov - config.cameraFov) * runBlend;
	fov += (desiredFov - fov) * PrototypeMath::Response(4.0f, deltaTime);
	camera.SetVerticalFovDegrees(fov);
}
