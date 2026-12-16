#pragma once
#include "HearingComponent.h"
#include "Component/Component.h"
#include <string>
#include <unordered_map>
struct ContentSoundSettings;

struct ObjectSoundRule
{
	std::string objectID;
	std::string event;
	float radius = 0.0f;
	float minImpactSpeed = 0.0f;
	float duration = 0.0f;
	float cooldown = 0.0f;
	StitchState reaction = StitchState::Suspicious;
	bool ignore = false;
	bool crossFloor = false;
	bool ignoreRadius = false;
	int priority = 0;
	std::string sfxID;
	// Set only by rows authored on a placed object (ObjectSoundEventComponent).
	std::string wav;
	float volume = 1.0f;
};

struct ObjectAudioEvent
{
	std::string sfxID;
	Vector3 position;
	float volumeScale = 1.0f;
	std::string wav;
};

/** 실제 음원 없이도 사물 이벤트의 수명/우선순위/층 예외를 검증할 수 있다. */
class ObjectSoundComponent final : public Component
{
public:
	bool Load();
	std::vector<ObjectSoundRule> rules;
	// Rows authored on placed objects, keyed by Trigger's instance (item id).
	// A row replaces the JSON rule of the same event for that object only.
	std::unordered_map<std::string, std::vector<ObjectSoundRule>> instanceRules;
	/** Returns the radius Stitch hears it from (cm), 0 when nothing he can hear fired (cooldown, Ignore, no rule). */
	float Trigger(const std::string& instance, const std::string& kind, const std::string& event, const Vector3& position,
		float impactSpeed = 0.0f, const ContentSoundSettings* settings = nullptr);
	void Step(float deltaTime, HearingComponent& hearing, const PrototypeConfig& config = {});
	/** 재생 사건은 Trigger당 한 번만 전달한다. Duration은 AI 자극 수명이다. */
	std::vector<ObjectAudioEvent> DrainAudioEvents();
	void Reset() { active.clear(); cooldowns.clear(); audioEvents.clear(); }
private:
	struct Active { ObjectSoundRule rule; Vector3 position; float remaining; };
	struct Cooldown { std::string key; float remaining; };
	std::vector<Active> active;
	std::vector<Cooldown> cooldowns;
	std::vector<ObjectAudioEvent> audioEvents;
};
