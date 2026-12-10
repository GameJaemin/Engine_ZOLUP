#pragma once

#include "BabyDollAudio.h"
#include "ObjectSoundComponent.h"

#include "AssetManager.h"
#include "Audio/AudioSystem.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <thread>
#include <utility>

inline void RunBabyDollAudioTests(const std::function<void(bool, const char*)>& check)
{
	BabyDollAudioFrame alertFrame;
	alertFrame.monsterState = StitchState::Chase;
	check(ShouldPlayMonsterAlert(alertFrame, StitchState::Patrol), "discovery roar fires when patrol becomes chase");
	check(ShouldPlayMonsterAlert(alertFrame, StitchState::Suspicious), "discovery roar fires when investigation becomes chase");
	check(!ShouldPlayMonsterAlert(alertFrame, StitchState::Chase), "sustained chase does not repeat discovery roar every frame");
	alertFrame.monsterEnabled = false;
	check(!ShouldPlayMonsterAlert(alertFrame, StitchState::Patrol), "disabled enemy cannot produce a discovery roar");
	alertFrame.monsterEnabled = true; alertFrame.mode = PlayerMode::Caught;
	check(!ShouldPlayMonsterAlert(alertFrame, StitchState::Patrol), "capture takes priority over discovery roar");
	alertFrame.mode = PlayerMode::Moving; alertFrame.monsterState = StitchState::Suspicious;
	check(!ShouldPlayMonsterAlert(alertFrame, StitchState::Patrol), "ordinary investigation does not announce discovery");
	std::mt19937 random(42);
	check(!ChooseSoundVariant(0, {}, random), "empty sound cues have no variant");
	check(ChooseSoundVariant(1, 0, random) == 0, "single sound cues remain playable");
	std::optional<std::size_t> previous;
	std::array<int, 5> counts{};
	bool valid = true;
	for (int index = 0; index < 2000; ++index)
	{
		const std::optional<std::size_t> next = ChooseSoundVariant(counts.size(), previous, random);
		if (!next || *next >= counts.size() || next == previous) { valid = false; break; }
		++counts[*next];
		previous = next;
	}
	check(valid, "random footsteps never repeat the previous sample across 2000 selections");
	check(std::all_of(counts.begin(), counts.end(), [](int count) { return count > 250 && count < 550; }), "random footsteps use all five variants");
	FootstepSoundClock steps;
	int contacts = 0;
	for (int index = 0; index < 100; ++index) { if (steps.Advance(2.0f, 100.0f)) { ++contacts; } }
	check(contacts == 4, "footsteps follow distance with two contacts per full stride");
	check(!steps.Advance(0.0f, 100.0f), "stationary players produce no footstep");
	check(!steps.Advance(1000.0f, 100.0f) && !steps.Advance(1.0f, 100.0f), "teleports discard accumulated footstep distance");
	steps.Reset();
	check(!steps.Advance(0.0f, 0.0f), "invalid stride does not produce a sound");
	check(!IsValidCueSetting(0.5f, std::numeric_limits<float>::quiet_NaN()), "NaN pitch is rejected");
	check(!IsValidCueSetting(1.1f, 1.0f) && !IsValidCueSetting(0.5f, 0.0f), "unsafe volume and pitch are rejected");
	BabyDollAudioFrame frame;
	const SoundscapeMix calm = CalculateSoundscapeMix(frame, 0.0f);
	frame.monsterState = StitchState::Chase;
	const SoundscapeMix chase = CalculateSoundscapeMix(frame, 0.0f);
	check(chase.player < calm.player && chase.room < calm.room && chase.threat >= calm.threat, "chase mix exposes enemy direction above player and ambience");
	const SoundscapeMix impact = CalculateSoundscapeMix(frame, 1.0f);
	check(impact.heart < chase.heart && impact.threat == chase.threat, "impact focus ducks masking sounds while preserving threat cues");
	frame.hidden = true;
	const SoundscapeMix hiding = CalculateSoundscapeMix(frame, 0.0f);
	check(hiding.heart > chase.heart && hiding.player < chase.player, "hiding shifts attention toward heart and nearby threats");
	frame.mode = PlayerMode::Caught;
	const SoundscapeMix caught = CalculateSoundscapeMix(frame, 0.0f);
	check(caught.heart == 0.0f && caught.player == 0.0f, "capture prevents competing heartbeat and player foley");
	check(HeartbeatPresentationGain(72) < 0.04f && HeartbeatPresentationGain(140) == 1.0f && HeartbeatPresentationGain(110) > HeartbeatPresentationGain(90), "heartbeat audibility rises smoothly with actual stress");
	frame = {};
	check(CanPlayMonsterPresence(frame), "nearby idle creature can breathe between events");
	frame.occluded = true;
	check(!CanPlayMonsterPresence(frame), "blocked creature does not add decorative idle vocals");
	frame.occluded = false; frame.sameFloor = false;
	check(!CanPlayMonsterPresence(frame), "other-floor creature does not add decorative idle vocals");
	frame.sameFloor = true; frame.monsterState = StitchState::Chase;
	check(!CanPlayMonsterPresence(frame), "chase suppresses unrelated idle vocals");
	frame.monsterState = StitchState::Patrol; frame.monsterPosition = {2000, 0, 0};
	check(!CanPlayMonsterPresence(frame), "distant idle creature stays quiet");
	steps.Reset();
	check(steps.Advance(42.0f, 84.0f), "one ladder movement produces one rung contact");
	const Vector3 fixture{0.0f, 489.0f, 0.0f};
	check(CalculateLampNoiseGain(2.0f, 2.0f, fixture, {}, true) > CalculateLampNoiseGain(0.24f, 2.0f, fixture, {}, true), "lamp buzz follows bright and flickering output intensity");
	check(CalculateLampNoiseGain(0.0f, 2.0f, fixture, {}, true) == 0.0f && CalculateLampNoiseGain(2.0f, 2.0f, fixture, {}, false) == 0.0f, "dark and paused lamps produce no buzz");
	check(CalculateLampNoiseGain(2.0f, 2.0f, fixture, {0.0f, 640.0f, 0.0f}, true) == 0.0f && CalculateLampNoiseGain(2.0f, 2.0f, fixture, {1600.0f, 0.0f, 0.0f}, true) == 0.0f, "other-floor and distant lamps are silent");
	float previousLampGain = 1.0f;
	bool smoothLampDistance = true;
	for (int cm = 0; cm <= 1600; cm += 10)
	{
		const float gain = CalculateLampNoiseGain(2.0f, 2.0f, fixture, {static_cast<float>(cm), 0.0f, 0.0f}, true);
		if (gain > previousLampGain || (cm > 0 && previousLampGain - gain > 0.003f)) { smoothLampDistance = false; }
		previousLampGain = gain;
	}
	check(smoothLampDistance, "lamp distance gain falls continuously without an on-off boundary");
	const float atOldEdge = CalculateLampNoiseGain(2.0f, 2.0f, fixture, {1000.0f, 0.0f, 0.0f}, true);
	const float afterOldEdge = CalculateLampNoiseGain(2.0f, 2.0f, fixture, {1001.0f, 0.0f, 0.0f}, true);
	check(atOldEdge > 0.0f && afterOldEdge > 0.0f && std::abs(atOldEdge - afterOldEdge) < 0.001f, "crossing the old ten-meter boundary does not switch lamp audio off");
	AssetManager assets;
	// 장치를 열지 않은 엔진 AudioSystem이다. 재생은 모두 실패한다.
	AudioSystem silent;
	BabyDollAudio audio;
	check(audio.Initialize(silent) && audio.GetCueCount() == 26, "base, prop, level radio/knock and UI tick cues load their WAV variants without an output device");
	check(!audio.Play("player_step") && !audio.Play("missing"), "unavailable output or cue fails without changing game state");
	audio.Shutdown();
	ObjectSoundComponent objects;
	objects.rules.push_back({"table", "Break", 1200.0f, 0.0f, 0.3f, 2.0f, StitchState::Suspicious, false, false, false, 2, "table_break"});
	objects.Trigger("table1", "table", "Break", {});
	objects.Trigger("table1", "table", "Break", {});
	const std::vector<ObjectAudioEvent> events = objects.DrainAudioEvents();
	check(events.size() == 1 && events[0].sfxID == "table_break", "object cooldown queues a single playback event");
	HearingComponent hearing;
	objects.Step(0.1f, hearing);
	check(objects.DrainAudioEvents().empty() && hearing.Hear({}).has_value(), "sustained hearing stimulus does not replay its audio every tick");
	objects.Reset();
	check(objects.DrainAudioEvents().empty(), "checkpoint reset clears pending audio events");
}

/** 그래픽 창 없이 기본 출력 장치로 큐를 확인하는 수동 청취용 실행 경로다. */
inline int RunBabyDollAudioPreview()
{
	AssetManager assets;
	AudioSystem system;
	if (!system.Initialize()) { return 1; }
	BabyDollAudio audio;
	if (!audio.Initialize(system)) { return 2; }
	system.SetListenerPose({0.0f, 105.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f});
	const std::pair<const char*, int> previews[] = {{"player_step", 450}, {"player_step", 450}, {"player_step", 450}, {"player_step", 450}, {"player_step", 450}, {"heartbeat", 800}, {"crawl_step", 650}, {"ladder_step", 650}, {"monster_step", 650}, {"monster_presence", 4400}, {"mistake", 800}, {"door_open", 800}, {"door_open_fast", 500}, {"door_open_slow", 1900}, {"monster_strain", 1100}, {"room_tone", 1200}, {"door_close", 1200}, {"crate_bump", 900}, {"table_break", 1500}, {"monster_alert", 3100}, {"roar", 3000}, {"caught", 1900}};
	int failures = 0;
	for (const std::pair<const char*, int>& preview : previews)
	{
		const char* cue = preview.first;
		const bool started = audio.Play(cue, {150.0f, 0.0f, 150.0f});
		std::printf("%s playback %s\n", started ? "PASS" : "FAIL", cue);
		if (!started) { ++failures; }
		std::this_thread::sleep_for(std::chrono::milliseconds(preview.second));
		system.Update();
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(2100));
	audio.Reset();
	system.SetListenerPose({0.0f, 105.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f});
	const bool attached = audio.Play("roar", {-600.0f, 0.0f, 0.0f}, 0.3f);
	for (int frame = 0; frame < 100; ++frame)
	{
		audio.UpdateMonsterPosition({-600.0f + 1200.0f * frame / 99.0f, 0.0f, 0.0f});
		system.Update();
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
	}
	std::printf("%s attached monster moves from left to right\n", attached ? "PASS" : "FAIL");
	if (!attached) { ++failures; }
	audio.Reset();
	const std::shared_ptr<const AudioClip> clip = AssetManager::Get().LoadAudioClip("Game/Content/BabyDoll/Audio/Horror/door_open_slow_2.wav");
	const std::optional<SoundID> slow = system.PlaySound2D(clip, { .volume = 0.05f, .pitch = 0.5f });
	const std::optional<SoundID> fast = system.PlaySound2D(clip, { .volume = 0.05f, .pitch = 2.0f });
	std::this_thread::sleep_for(std::chrono::milliseconds(1100));
	const bool pitchWorks = slow && fast && system.IsSoundPlaying(*slow) && !system.IsSoundPlaying(*fast);
	std::printf("%s pitch changes playback duration\n", pitchWorks ? "PASS" : "FAIL");
	if (!pitchWorks) { ++failures; }
	if (slow) { system.StopSound(*slow); }
	audio.Shutdown();
	system.Shutdown();
	std::printf("BabyDoll audio: %d failure(s)\n", failures);
	return failures ? 1 : 0;
}
