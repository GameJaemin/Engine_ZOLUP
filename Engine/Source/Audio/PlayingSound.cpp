#include "PlayingSound.h"

#include "AudioClip.h"
#include "Core/Math/Vector3.h"

#include <cstdint>
#include <span>
#include <utility>

PlayingSound::PlayingSound(std::shared_ptr<const AudioClip> newClip, SoundID newSoundID)
	: clip(std::move(newClip)), soundID(newSoundID)
{
}

PlayingSound::~PlayingSound()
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

bool PlayingSound::Start(ma_engine& engine, const SoundPlayOptions& options)
{
	if (!InitializeSound(engine, MA_SOUND_FLAG_NO_SPATIALIZATION)) { return false; }

	ApplyPlayOptions(options);
	return ma_sound_start(&sound) == MA_SUCCESS;
}

bool PlayingSound::Start(ma_engine& engine, const Vector3& audioPosition, float minDistanceMeters, float maxDistanceMeters, const SoundPlayOptions& options)
{
	if (!InitializeSound(engine, 0)) { return false; }

	SetPosition(audioPosition);
	ma_sound_set_min_distance(&sound, minDistanceMeters);
	if (maxDistanceMeters > 0.0f)
	{
		// 역거리 모델은 최대 거리에서 감쇠를 멈출 뿐 무음이 되지 않아 선형 모델로 바꾼다.
		ma_sound_set_attenuation_model(&sound, ma_attenuation_model_linear);
		ma_sound_set_max_distance(&sound, maxDistanceMeters);
	}
	ApplyPlayOptions(options);
	return ma_sound_start(&sound) == MA_SUCCESS;
}

void PlayingSound::ApplyPlayOptions(const SoundPlayOptions& options)
{
	SetVolume(options.volume, 0);
	SetLooping(options.isLooping);
	ma_sound_set_pitch(&sound, options.pitch);
}

bool PlayingSound::InitializeSound(ma_engine& engine, ma_uint32 soundFlags)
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

bool PlayingSound::SetPosition(const Vector3& audioPosition)
{
	if (!isSoundInitialized) { return false; }

	ma_sound_set_position(&sound, audioPosition.x, audioPosition.y, audioPosition.z);
	return true;
}

bool PlayingSound::SetVolume(float volume, ma_uint64 fadeMilliseconds)
{
	if (!isSoundInitialized) { return false; }

	// 볼륨은 페이더로만 다룬다. ma_sound_set_volume과 섞으면 두 값이 곱해진다.
	const float startVolume = fadeMilliseconds == 0 ? volume : -1.0f;
	ma_sound_set_fade_in_milliseconds(&sound, startVolume, volume, fadeMilliseconds);
	return true;
}

bool PlayingSound::SetLooping(bool isLooping)
{
	if (!isSoundInitialized) { return false; }

	ma_sound_set_looping(&sound, isLooping ? MA_TRUE : MA_FALSE);
	return true;
}

bool PlayingSound::HasEnded() const
{
	return isSoundInitialized && ma_sound_at_end(&sound) == MA_TRUE;
}
