#pragma once

#include "PrototypeTypes.h"

#include "Component/Component.h"

#include <cstdint>
#include <optional>

class GameplaySpace;

struct SoundStimulus
{
	Vector3 position;
	float radius = 0.0f;
	SoundKind kind = SoundKind::Object;
	int floor = 0;
	bool player = true;
	std::uint64_t sequence = 0;
	bool crossFloor = false;
	bool ignoreRadius = false;
	int priority = 0;
	std::optional<StitchState> reaction;
};

/** 매 틱 BeginFrame -> Emit -> Hear 순서로 사용한다. 실제 음원 재생과 독립이다. */
class HearingComponent final : public Component
{
public:
	void BeginFrame() { stimuli.clear(); }
	void Emit(const Vector3& position, float radius, SoundKind kind, bool player = true, int floor = 0,
		bool crossFloor = false, bool ignoreRadius = false, int priority = 0, std::optional<StitchState> reaction = std::nullopt);
	std::optional<SoundStimulus> Hear(const Vector3& listener, int floor = 0) const;
	void SetV4Space(const GameplaySpace* value) { soundSpace = value; }
	static int Rank(const SoundStimulus& value, bool v4) { return v4 && value.kind == SoundKind::Forced ? 3 : v4 && value.kind == SoundKind::Lure ? 2 : value.player ? 1 : 0; }
	/** v5 4.5: rank (lure/radio > player > object), then the data Priority, then the sound nearest the listener;
	 *  the newer sound only breaks an exact distance tie. True when candidate should replace current. */
	static bool Prefer(const SoundStimulus& candidate, const SoundStimulus& current, const Vector3& listener, bool v4)
	{
		const int a = Rank(candidate, v4), b = Rank(current, v4);
		if (a != b) { return a > b; }
		if (candidate.priority != current.priority) { return candidate.priority > current.priority; }
		// Player sounds all come from the one player: the newest position is the true one.
		if (candidate.player && current.player) { return candidate.sequence > current.sequence; }
		const float candidateDistance = PrototypeMath::Distance(listener, candidate.position);
		const float currentDistance = PrototypeMath::Distance(listener, current.position);
		if (std::abs(candidateDistance - currentDistance) > 0.5f) { return candidateDistance < currentDistance; }
		return candidate.sequence > current.sequence;
	}
	static float FootRadius(float speed, float maximumSpeed, const PrototypeConfig* tuning=nullptr);
	std::uint64_t GetSequence() const { return sequence; }
	void RestoreSequence(std::uint64_t value) { sequence=value; stimuli.clear(); }

private:
	const GameplaySpace* soundSpace = nullptr;
	std::vector<SoundStimulus> stimuli;
	std::uint64_t sequence = 0;
};
