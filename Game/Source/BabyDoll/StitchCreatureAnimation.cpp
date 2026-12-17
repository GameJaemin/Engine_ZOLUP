#include "StitchCreatureAnimation.h"

#include "PoseAnimatorComponent.h"

#include <algorithm>

namespace
{
	// 문서 3-1: 놓친 뒤 정찰 Listen은 2.2초에 맞춘다(1.29초 클립을 약 0.6배로).
	constexpr float ListenSeconds = 2.2f;
	constexpr float LocomotionBlend = 0.2f;
	constexpr float OpenBlend = 0.1f;
	constexpr float CloseFinishBlend = 0.2f;
	// 전신 클립이 닫힌 포즈로 시작하는 리그에서 열린 촉수를 거둬들이며 넘어가는 시간.
	constexpr float RetractBlend = 0.25f;
}

bool StitchCreatureAnimation::Supports(const BabyDollCharacter& character)
{
	if (!character.IsCustom()) { return false; }
	for (const char* role : {"tentacleOut", "tentacleLoop", "tentacleIn"})
		if (!character.clips.contains(role)) { return false; }
	return true;
}

void StitchCreatureAnimation::Reset()
{
	tentacles = Tentacles::Closed;
	fullBody = FullBody::None;
	role = {};
	fullBodyRate = 1.0f;
	fidgetTimer = -1.0f;
	roarElapsed = 0.0f;
	wasRoaring = false;
}

bool StitchCreatureAnimation::PlayBase(PoseAnimatorComponent& animator, const BabyDollCharacter& character, std::string_view nextRole, float blend, bool loop, bool restart)
{
	if (!character.clips.contains(std::string(nextRole))) { nextRole = "idle"; }
	const std::string_view clip = character.Clip(nextRole);
	if (!restart && role == nextRole && animator.GetClipName() == clip) { return true; }
	const bool locomotion = nextRole == "walk" || nextRole == "run";
	const bool wasLocomotion = role == "walk" || role == "run";
	role = nextRole;
	return animator.Play(clip, blend, loop, locomotion && wasLocomotion, restart);
}

void StitchCreatureAnimation::PlayFullBody(PoseAnimatorComponent& animator, const BabyDollCharacter& character, std::string_view nextRole, FullBody kind, float rate)
{
	// 문서 기준 리그: 전신 클립이 열린 포즈에서 시작·끝나므로 레이어만 끄고 바로 잇는다(0.1초).
	// 닫힌 포즈로 시작하는 리그: 열린 촉수를 거둬들이며 넘어가고, 끝나면 닫힌 상태로 본다.
	const float blend = character.fullBodyTentaclesOpen ? OpenBlend : RetractBlend;
	animator.StopLayer(blend);
	PlayBase(animator, character, nextRole, blend, false, true);
	fullBody = kind;
	fullBodyRate = rate;
	tentacles = character.fullBodyTentaclesOpen ? Tentacles::Open : Tentacles::Closed;
}

float StitchCreatureAnimation::NextFidgetDelay(const BabyDollCharacter& character)
{
	random ^= random << 13; random ^= random >> 17; random ^= random << 5;
	const float unit = static_cast<float>(random & 0xffffu) / 65535.0f;
	return character.fidgetMinSeconds + (character.fidgetMaxSeconds - character.fidgetMinSeconds) * unit;
}

void StitchCreatureAnimation::PlayCatch(PoseAnimatorComponent& animator, const BabyDollCharacter& character)
{
	PlayFullBody(animator, character, "catch", FullBody::Smash, 1.0f);
	// Jumpscare: the tentacles burst out of his body over the catch pose, at the
	// clip's own speed (1 s, done before the fade). Out starts closed, so open
	// tentacles snap shut and burst out again.
	if (animator.PlayLayer(character.Clip("tentacleOut"), 0.0f, false)) { tentacles = Tentacles::Opening; }
}

float StitchCreatureAnimation::Update(PoseAnimatorComponent& animator, const BabyDollCharacter& character, const Input& input)
{
	const bool chase = input.state == StitchState::Chase;
	const bool smashing = input.action == StitchAction::Smashing;
	const bool roaring = input.action == StitchAction::Roaring;
	// 포효 남은 시간은 직접 잰다. 대본·문 두드리기 중에는 AI의 행동 시간이 흐르지 않는다.
	roarElapsed = roaring ? (wasRoaring ? roarElapsed + input.deltaTime : 0.0f) : 0.0f;
	wasRoaring = roaring;

	// 0. 상행 벨트 등반: 양손으로 통로 벽을 번갈아 짚는 Climb 루프. 다른 동작보다 먼저이며, 촉수는 거둔다.
	//    손이 벽에서 미끄러지지 않게 실제 이동 속도로 재생 속도를 맞춘다. 붙잡혀 서 있을 때도 느리게 허우적댄다.
	if (input.climbing && character.clips.contains("climb"))
	{
		if (role != "climb")
		{
			animator.StopLayer(RetractBlend);
			tentacles = Tentacles::Closed;
			fullBody = FullBody::None;
			fidgetTimer = -1.0f;
		}
		PlayBase(animator, character, "climb", RetractBlend, true);
		return std::clamp(input.climbSpeed / ClimbReferenceSpeed, 0.35f, 2.0f);
	}

	if (smashing && input.lureSmashing)
	{
		if (fullBody != FullBody::Smash || role != "smash")
			PlayFullBody(animator, character, "smash", FullBody::Smash, 1.0f);
		const float duration = animator.GetCurrentClipDuration();
		if (duration > 0.0f && role == "smash")
		{
			animator.SetCyclePosition(input.actionTime / duration);
			return 0.0f;
		}
	}

	// 1. 전신 1회 재생. Smash·Scream은 중간에 끊지 않는다(문서 5장). 랜덤 동작은 순찰을 벗어나면 즉시 끊는다.
	if (fullBody == FullBody::Fidget)
	{
		const bool patrolling = input.state == StitchState::Patrol && (input.action == StitchAction::Moving || input.action == StitchAction::Waiting);
		if (!patrolling || animator.IsFinished()) { fullBody = FullBody::None; fidgetTimer = NextFidgetDelay(character); }
		else { return 1.0f; }
	}
	else if (fullBody != FullBody::None)
	{
		if (!animator.IsFinished()) { return fullBodyRate; }
		fullBody = FullBody::None;
	}

	// 2. 전신 동작.
	if (smashing)
	{
		// 문을 계속 두드리면 끝날 때마다 다시 내려친다.
		PlayFullBody(animator, character, "smash", FullBody::Smash, 1.0f);
		return fullBodyRate;
	}
	// Scream: 촉수가 열려 있거나 추격 중일 때(문서 3-2, Smash 뒤 포효 포함), 또는 대본·문 두드리기 포효. AI의 닫힌 상태 정찰 포효는 Scream이 아니다(문서 3-1).
	const bool screamReady = character.fullBodyTentaclesOpen ? tentacles == Tentacles::Open : tentacles != Tentacles::Opening;
	if (roaring && (tentacles == Tentacles::Open || chase || input.scripted) && screamReady)
	{
		// 포효 시간 안에 끝나게 속도를 맞춘다: 2초면 1배, 1.5초면 1.36배.
		const float remaining = input.roarTime - roarElapsed;
		const float duration = animator.GetClipDuration(character.Clip("roar"));
		if (remaining > 0.4f && duration > 0.0f)
		{
			PlayFullBody(animator, character, "roar", FullBody::Scream, std::clamp(duration / remaining, 0.5f, 2.5f));
			return fullBodyRate;
		}
	}
	// 문서 기준 리그에서 닫힌 채 대본 포효가 오면 먼저 촉수를 연다(아래 3에서 Out → 열리면 Scream).
	const bool wantOpen = chase || (roaring && input.scripted && character.fullBodyTentaclesOpen && roarElapsed < input.roarTime - 1.0f);

	// 3. 촉수 레이어 전환. Tentacle_Out / Tentacle_In 재생 중에는 끊지 않는다.
	switch (tentacles)
	{
	case Tentacles::Closed:
	{
		// tentacleOutSeconds가 있으면 그 시간에 맞춰 Out을 느리게(또는 빠르게) 재생한다.
		const float outDuration = animator.GetClipDuration(character.Clip("tentacleOut"));
		const float outRate = character.tentacleOutSeconds > 0.0f && outDuration > 0.0f ? outDuration / character.tentacleOutSeconds : 1.0f;
		if (wantOpen && animator.PlayLayer(character.Clip("tentacleOut"), OpenBlend, false, outRate)) { tentacles = Tentacles::Opening; }
	}
		break;
	case Tentacles::Opening:
		if (animator.IsLayerFinished())
		{
			animator.PlayLayer(character.Clip("tentacleLoop"), 0.0f, true); // 끝 포즈 = 반복 첫 포즈
			tentacles = Tentacles::Open;
		}
		break;
	case Tentacles::Open:
		if (!wantOpen && !(roaring && input.scripted))
		{
			// 반복 도중에서 닫으면 포즈가 튀므로 짧게 섞는다. 전신 동작 직후면 레이어가 꺼져 있어 바로 이어진다.
			const bool fromLoop = animator.GetLayerClipName() == character.Clip("tentacleLoop");
			animator.PlayLayer(character.Clip("tentacleIn"), fromLoop ? 0.12f : 0.0f, false);
			tentacles = Tentacles::Closing;
		}
		else if (animator.GetLayerClipName() != character.Clip("tentacleLoop"))
		{
			animator.PlayLayer(character.Clip("tentacleLoop"), OpenBlend, true);
		}
		break;
	case Tentacles::Closing:
		if (animator.IsLayerFinished())
		{
			animator.StopLayer(CloseFinishBlend);
			tentacles = Tentacles::Closed;
		}
		break;
	}

	// 4. 아래에 깔리는 전신(다리·몸) 클립.
	const bool closed = tentacles == Tentacles::Closed;
	const bool searching = !chase && (input.action == StitchAction::Listening || input.action == StitchAction::Looking);
	// 닫힌 상태의 AI 포효는 정찰 Listen을 이어간다(문서 3-1: 심박 안 들림 → Listen → 순찰).
	if (searching || (roaring && !input.scripted && (closed || tentacles == Tentacles::Closing)))
	{
		const float duration = animator.GetClipDuration(character.Clip("listen"));
		PlayBase(animator, character, "listen", LocomotionBlend, true);
		fidgetTimer = -1.0f;
		return duration > 0.0f ? duration / ListenSeconds : 1.0f;
	}

	// 순찰 중 랜덤 동작(Listen / Tentacle_Hi 50:50). 촉수가 닫힌 순찰 중에 시간을 재고, 미끄러지지 않게 멈춰 있을 때 낸다.
	const bool patrolling = input.state == StitchState::Patrol && closed && !roaring
		&& (input.action == StitchAction::Moving || input.action == StitchAction::Waiting);
	if (patrolling && character.fidgetMaxSeconds > 0.0f)
	{
		if (fidgetTimer < 0.0f) { fidgetTimer = NextFidgetDelay(character); }
		fidgetTimer = (std::max)(0.0f, fidgetTimer - input.deltaTime);
		if (fidgetTimer <= 0.0f && !input.locomoting)
		{
			random ^= random << 13; random ^= random >> 17; random ^= random << 5;
			const std::string_view pick = (random & 1u) && character.clips.contains("fidget") ? "fidget" : "listen";
			PlayBase(animator, character, pick, LocomotionBlend, false, true);
			fullBody = FullBody::Fidget;
			fullBodyRate = 1.0f;
			return 1.0f;
		}
	}
	else if (!patrolling) { fidgetTimer = -1.0f; }

	if (input.locomoting)
	{
		PlayBase(animator, character, input.state == StitchState::Patrol ? "walk" : "run", LocomotionBlend, true);
		return input.locomotionRate;
	}
	// 멈춰 있을 때: 전용 대기 클립이 없으면(idle = 걷기 클립) 걷기 첫 포즈로 서 있는다. 걷는 시늉을 하지 않는다.
	const bool idleIsWalk = character.Clip("idle") == character.Clip("walk");
	if (idleIsWalk && role != "idle") { PlayBase(animator, character, "idle", LocomotionBlend, true, true); }
	else { PlayBase(animator, character, "idle", LocomotionBlend, true); }
	return idleIsWalk ? 0.0f : 1.0f;
}
