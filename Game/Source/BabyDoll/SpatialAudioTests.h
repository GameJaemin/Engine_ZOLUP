#pragma once

#include "Audio/AudioClip.h"
#include "AssetManager.h"
#include "SoundscapeMix.h"
#include "BabyDollPlayingSound.h"
#include "BabyDollPlaybackOptions.h"
#include "Core/Math/Vector3.h"

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

/** 출력 장치 없이 실제 공간화 결과의 좌우 채널 에너지를 비교한다. 위치는 miniaudio의 m 단위다. */
inline void RunSpatialAudioTests(const std::function<void(bool, const char*)>& check)
{
	ma_engine_config config = ma_engine_config_init();
	config.noDevice = MA_TRUE;
	config.channels = 2;
	config.sampleRate = 44100;
	ma_engine engine;
	const bool initialized = ma_engine_init(&config, &engine) == MA_SUCCESS;
	check(initialized, "offline stereo engine initializes for spatial audio verification");
	if (!initialized) { return; }
	ma_engine_listener_set_position(&engine, 0, 0.0f, 0.0f, 0.0f);
	ma_engine_listener_set_direction(&engine, 0, 0.0f, 0.0f, -1.0f);
	std::vector<float> tone(44100);
	for (std::size_t index = 0; index < tone.size(); ++index) { tone[index] = 0.1f * std::sin(static_cast<float>(index) * 440.0f * 6.2831853f / 44100.0f); }
	const std::shared_ptr<const AudioClip> clip = std::make_shared<const AudioClip>("Spatial test tone", "", std::move(tone), 1, 44100);
	const std::function<std::array<double, 2>()> readEnergy = [&]()
	{
		std::array<float, 8192> frames{};
		std::array<double, 2> energy{};
		if (ma_engine_read_pcm_frames(&engine, frames.data(), 4096, nullptr) != MA_SUCCESS) { return energy; }
		for (std::size_t frame = 256; frame < 4096; ++frame)
		{
			energy[0] += frames[frame * 2] * frames[frame * 2];
			energy[1] += frames[frame * 2 + 1] * frames[frame * 2 + 1];
		}
		return energy;
	};
	const std::function<std::array<double, 2>(const Vector3&)> renderAt = [&](const Vector3& position)
	{
		BabyDollPlayingSound sound(clip, SoundID{1});
		if (!sound.Start(engine, position, 1.0f, {0.4f, 1.0f, 2000.0f})) { return std::array<double, 2>{}; }
		return readEnergy();
	};
	const std::array<double, 2> right = renderAt({3.0f, 0.0f, 0.0f});
	const std::array<double, 2> left = renderAt({-3.0f, 0.0f, 0.0f});
	check(right[1] > right[0] * 1.5 && right[1] > 0.001, "monster on the right produces stronger right-channel output");
	check(left[0] > left[1] * 1.5 && left[0] > 0.001, "monster on the left produces stronger left-channel output");
	const std::array<double, 2> nearEnergy = renderAt({0.0f, 0.0f, -3.0f});
	const std::array<double, 2> farEnergy = renderAt({0.0f, 0.0f, -12.0f});
	const std::array<double, 2> beyond = renderAt({0.0f, 0.0f, -25.0f});
	check(nearEnergy[0] + nearEnergy[1] > (farEnergy[0] + farEnergy[1]) * 3.0, "monster sound becomes quieter with distance");
	check(beyond[0] + beyond[1] < 0.000001, "monster sound reaches silence beyond its configured range");
	ma_engine_listener_set_direction(&engine, 0, 0.0f, 0.0f, 1.0f);
	const std::array<double, 2> turned = renderAt({3.0f, 0.0f, 0.0f});
	check(turned[0] > turned[1] * 1.5, "turning the listener reverses the perceived side");
	ma_engine_listener_set_direction(&engine, 0, 0.0f, 0.0f, -1.0f);
	{
		BabyDollPlayingSound moving(clip, SoundID{2});
		const bool started = moving.Start(engine, {3.0f, 0.0f, 0.0f}, 1.0f, {0.4f, 1.0f, 2000.0f});
		readEnergy();
		moving.SetPosition({-3.0f, 0.0f, 0.0f});
		const std::array<double, 2> moved = readEnergy();
		check(started && moved[0] > moved[1] * 1.5, "an already-playing attached sound follows a moving source");
	}
	{
		BabyDollPlayingSound loop(clip, SoundID{3});
		const bool started = loop.Start(engine, {0.4f, 1.0f, 0.0f, true});
		for (int i = 0; i < 15; ++i) { readEnergy(); }
		const auto audible = readEnergy();
		check(started && !loop.HasEnded() && audible[0] + audible[1] > 0.001, "ambience loops beyond source duration without restarting");
		check(loop.SetVolume(0.0f, 0.05f), "playing sounds accept a smooth volume transition");
		readEnergy();
		const auto muted = readEnergy();
		check(muted[0] + muted[1] < 0.000001, "volume fade reaches silence on the actual offline audio graph");
		loop.SetVolume(0.4f, 0.05f); readEnergy();
		const auto restored = readEnergy();
		check(restored[0] + restored[1] > 0.001, "live mix can restore an already playing loop");
		check(!loop.SetVolume(1.1f, 0.1f) && !loop.SetVolume(0.2f, -1.0f), "invalid live gain and fade duration are rejected");
	}
	{
		AssetManager assets;
		const auto lampClip = assets.LoadAudioClip("Game/Content/BabyDoll/Audio/LampNoise.wav");
		check(lampClip && lampClip->GetChannelCount() == 1, "lamp noise decodes as a localized mono emitter");
		if (lampClip)
		{
			BabyDollPlayingSound lamp(lampClip, SoundID{4});
			const bool started = lamp.Start(engine, {3.0f, 3.84f, 0.0f}, 2.0f, {0.22f, 1.0f, LampNoiseAttenuationDistanceCm, true});
			const auto rightLamp = readEnergy();
			ma_engine_listener_set_direction(&engine, 0, 0.0f, 0.0f, 1.0f);
			readEnergy();
			const auto turnedLamp = readEnergy();
			check(started && rightLamp[1] > rightLamp[0] * 1.3 && turnedLamp[0] > turnedLamp[1] * 1.3, "fixed overhead lamp changes audible side when listener turns");
			for (int i = 0; i < 94; ++i) { readEnergy(); }
			check(!lamp.HasEnded(), "actual lamp noise loops past its five-second source");
			ma_engine_listener_set_position(&engine, 0, 0.0f, 0.0f, 25.0f);
			readEnergy();
			const auto distantLamp = readEnergy();
			check(distantLamp[0] + distantLamp[1] < 0.000001, "lamp engine attenuation is silent beyond its outer safety range");
			ma_engine_listener_set_position(&engine, 0, 0.0f, 0.0f, 0.0f);
			lamp.SetVolume(0.0f, LampNoiseFadeSeconds);
			const auto fadingLamp = readEnergy();
			for (int i = 0; i < 6; ++i) { readEnergy(); }
			const auto silentLamp = readEnergy();
			check(fadingLamp[0] + fadingLamp[1] > 0.000001 && silentLamp[0] + silentLamp[1] < 0.000001 && !lamp.HasEnded(), "lamp fades out over time while its loop continues silently");
			lamp.SetVolume(0.22f, LampNoiseFadeSeconds);
			const auto approachingLamp = readEnergy();
			for (int i = 0; i < 5; ++i) { readEnergy(); }
			const auto nearLamp = readEnergy();
			check(nearLamp[0] + nearLamp[1] > (approachingLamp[0] + approachingLamp[1]) * 4.0 && !lamp.HasEnded(), "returning to a lamp fades the existing loop in gradually");
		}
	}
	ma_engine_uninit(&engine);
}
