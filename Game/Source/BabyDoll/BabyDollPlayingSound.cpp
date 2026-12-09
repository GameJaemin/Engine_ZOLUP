#include "BabyDollPlayingSound.h"

#include "Audio/AudioClip.h"
#include "BabyDollPlaybackOptions.h"
#include "Core/Math/Vector3.h"

#include <cstdint>
#include <cmath>
#include <span>
#include <utility>

BabyDollPlayingSound::BabyDollPlayingSound(std::shared_ptr<const AudioClip> newClip, SoundID newSoundID)
	: clip(std::move(newClip)), soundID(newSoundID)
{
}

BabyDollPlayingSound::~BabyDollPlayingSound()
{
	if (isSoundInitialized)
	{
		ma_sound_uninit(&sound);
	}

	if (isBufferInitialized)
	{
		ma_audio_buffer_uninit(&buffer);
	}
}

bool BabyDollPlayingSound::Start(ma_engine& engine, const BabyDollPlaybackOptions& options)
{
	if (!options.IsValid()) { return false; }
	if (!InitializeSound(engine, MA_SOUND_FLAG_NO_SPATIALIZATION)) { return false; }

	ma_sound_set_volume(&sound, 1.0f);
	ma_sound_set_fade_in_milliseconds(&sound, options.volume, options.volume, 0);
	ma_sound_set_looping(&sound, options.looping ? MA_TRUE : MA_FALSE);
	ma_sound_set_pitch(&sound, options.pitch);
	return ma_sound_start(&sound) == MA_SUCCESS;
}

bool BabyDollPlayingSound::Start(ma_engine& engine, const Vector3& audioPosition, float minDistanceMeters, const BabyDollPlaybackOptions& options)
{
	if (!options.IsValid()) { return false; }
	if (!InitializeSound(engine, 0)) { return false; }

	ma_sound_set_volume(&sound, 1.0f);
	ma_sound_set_fade_in_milliseconds(&sound, options.volume, options.volume, 0);
	ma_sound_set_looping(&sound, options.looping ? MA_TRUE : MA_FALSE);
	ma_sound_set_pitch(&sound, options.pitch);
	SetPosition(audioPosition);
	ma_sound_set_min_distance(&sound, minDistanceMeters);
	if (options.maxDistanceCm > 0.0f)
	{
		ma_sound_set_attenuation_model(&sound, ma_attenuation_model_linear);
		ma_sound_set_max_distance(&sound, options.maxDistanceCm * 0.01f);
		// Linear gain reaches exactly minGain at maxDistance (v5 roar: 100% at 5 m -> 20% at 80 m).
		ma_sound_set_rolloff(&sound, 1.0f - options.minGain);
		ma_sound_set_min_gain(&sound, options.minGain);
	}
	return ma_sound_start(&sound) == MA_SUCCESS;
}

bool BabyDollPlayingSound::InitializeSound(ma_engine& engine, ma_uint32 soundFlags)
{
	if (!clip || isBufferInitialized) { return false; }

	const std::span<const float> samples = clip->GetSamples();
	const std::uint32_t channelCount = clip->GetChannelCount();
	const std::uint32_t sampleRate = clip->GetSampleRate();
	if (channelCount == 0 || channelCount > MA_MAX_CHANNELS || sampleRate == 0) { return false; }
	if (samples.empty() || samples.size() % channelCount != 0) { return false; }

	const ma_uint64 frameCount = samples.size() / channelCount;
	ma_audio_buffer_config config = ma_audio_buffer_config_init(ma_format_f32, channelCount, frameCount, samples.data(), nullptr);
	config.sampleRate = sampleRate;

	if (ma_audio_buffer_init(&config, &buffer) != MA_SUCCESS) { return false; }
	isBufferInitialized = true;

	if (ma_sound_init_from_data_source(&engine, &buffer, soundFlags, nullptr, &sound) != MA_SUCCESS) { return false; }
	isSoundInitialized = true;

	return true;
}

bool BabyDollPlayingSound::SetPosition(const Vector3& audioPosition)
{
	if (!isSoundInitialized) { return false; }

	ma_sound_set_position(&sound, audioPosition.x, audioPosition.y, audioPosition.z);
	return true;
}

bool BabyDollPlayingSound::SetVolume(float volume, float fadeSeconds)
{
	if (!isSoundInitialized || !std::isfinite(volume) || volume < 0.0f || volume > 1.0f || !std::isfinite(fadeSeconds) || fadeSeconds < 0.0f || fadeSeconds > 2.0f) { return false; }
	ma_sound_set_fade_in_milliseconds(&sound, -1.0f, volume, static_cast<ma_uint64>(fadeSeconds * 1000.0f));
	return true;
}

bool BabyDollPlayingSound::HasEnded() const
{
	return isSoundInitialized && ma_sound_at_end(&sound) == MA_TRUE;
}
