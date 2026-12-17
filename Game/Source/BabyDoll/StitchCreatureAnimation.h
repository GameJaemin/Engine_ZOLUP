#pragma once

#include "CharacterContent.h"
#include "PrototypeTypes.h"

#include <cstdint>
#include <string_view>

class PoseAnimatorComponent;

/**
 * 촉수 몬스터(Creature) 애니메이션 전환. Docs/Creature_Animation.md 기준.
 * 촉수 닫힘(Patrol_Walk/Listen/Tentacle_Hi/Run)과 촉수 열림(Run + 상체 레이어 Tentacle_Loop, Smash, Scream)
 * 사이는 반드시 Tentacle_Out / Tentacle_In 레이어를 거친다. AI 판단은 바꾸지 않고 상태만 읽는다.
 */
class StitchCreatureAnimation
{
public:
	struct Input
	{
		StitchState state = StitchState::Patrol;
		StitchAction action = StitchAction::Moving;
		float actionTime = 0.0f;
		bool lureSmashing = false; // actionTime is the current Smash clip time in seconds
		bool locomoting = false;
		float locomotionRate = 1.0f; // 이동 속도 / 기준 속도
		float roarTime = 2.0f;
		float deltaTime = 0.0f;
		bool scripted = false; // 대본·문 두드리기가 행동을 정하는 중
		bool climbing = false; // 상행 벨트에서 통로 벽을 짚으며 올라오는 중(대본)
		float climbSpeed = 0.0f; // 그때 실제 이동 속도(cm/s)
	};
	enum class Tentacles { Closed, Opening, Open, Closing };

	/** 역할 tentacleOut/Loop/In이 모두 연결된 캐릭터만 이 전환을 쓴다. */
	static bool Supports(const BabyDollCharacter& character);
	/** Climb 클립 1회 재생(0.833초)에 오르는 거리(손 두 번 x 120cm) 기준 속도 cm/s. Tools/AssetPipeline/BuildStitchClimb.py와 같다. */
	static constexpr float ClimbReferenceSpeed = 288.0f;

	void Reset();
	/** 이번 프레임에 재생할 클립을 고르고 기본 클립 재생 속도를 돌려준다. animator->Step 전에 호출한다. */
	float Update(PoseAnimatorComponent& animator, const BabyDollCharacter& character, const Input& input);
	/** 잡기 연출: 레이어를 끄고 catch 역할을 1회 재생한다. */
	void PlayCatch(PoseAnimatorComponent& animator, const BabyDollCharacter& character);

	Tentacles GetTentacles() const { return tentacles; }
	std::string_view GetRole() const { return role; }

private:
	enum class FullBody { None, Smash, Scream, Fidget };
	void PlayFullBody(PoseAnimatorComponent& animator, const BabyDollCharacter& character, std::string_view nextRole, FullBody kind, float rate);
	bool PlayBase(PoseAnimatorComponent& animator, const BabyDollCharacter& character, std::string_view nextRole, float blend, bool loop, bool restart = false);
	float NextFidgetDelay(const BabyDollCharacter& character);

	Tentacles tentacles = Tentacles::Closed;
	FullBody fullBody = FullBody::None;
	std::string_view role;
	float fullBodyRate = 1.0f;
	float fidgetTimer = -1.0f;
	float roarElapsed = 0.0f;
	bool wasRoaring = false;
	std::uint32_t random = 0x5eed1234u;
};
