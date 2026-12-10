#include "PlayingSound.h"

#include "AudioClip.h"
#include "Core/Math/Vector3.h"

#include <cstdint>
#include <span>
#include <utility>

PlayingSound::PlayingSound(std::shared_ptr<const AudioClip> newClip, SoundID newSoundID, SoundGroupID newGroup, std::uint32_t newListenerIndex)
	: clip(std::move(newClip)), soundID(newSoundID), group(newGroup), listenerIndex(newListenerIndex)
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

bool PlayingSound::Start(ma_engine& engine, const SoundPlayOptions& options, bool startPaused)
{
	if (!InitializeSound(engine, MA_SOUND_FLAG_NO_SPATIALIZATION)) { return false; }

	ApplyPlayOptions(options);
	return startPaused || ma_sound_start(&sound) == MA_SUCCESS;
}

bool PlayingSound::Start(ma_engine& engine, const Vector3& audioPosition, float minDistanceMeters, float maxDistanceMeters, float volumeAtMaxDistance, const SoundPlayOptions& options, bool startPaused)
{
	if (!InitializeSound(engine, 0)) { return false; }

	SetPosition(audioPosition);
	ma_sound_set_min_distance(&sound, minDistanceMeters);
	if (maxDistanceMeters > 0.0f)
	{
		// 역거리 모델은 최대 거리에서 감쇠를 멈출 뿐 무음이 되지 않아 선형 모델로 바꾼다.
		ma_sound_set_attenuation_model(&sound, ma_attenuation_model_linear);
		ma_sound_set_max_distance(&sound, maxDistanceMeters);
		// 선형 모델은 최소 거리에서 1, 최대 거리에서 1 - rolloff가 된다. rolloff를 1 - 값으로 두면 최대 거리에서 정확히 그 값이 되고, min_gain이 더 먼 곳에서도 그 값을 유지시킨다.
		ma_sound_set_rolloff(&sound, 1.0f - volumeAtMaxDistance);
		ma_sound_set_min_gain(&sound, volumeAtMaxDistance);
	}
	ApplyPlayOptions(options);
	return startPaused || ma_sound_start(&sound) == MA_SUCCESS;
}

bool PlayingSound::SetPaused(bool isPaused)
{
	if (!isSoundInitialized) { return false; }

	// ma_sound_stop은 재생 위치를 그대로 두고, ma_sound_start는 끝에 도달하지 않은 소리를 그 자리에서 잇는다.
	return (isPaused ? ma_sound_stop(&sound) : ma_sound_start(&sound)) == MA_SUCCESS;
}

void PlayingSound::ApplyPlayOptions(const SoundPlayOptions& options)
{
	// ma_sound_set_fade_*는 오디오 스레드가 다음 처리 때 적용하는 한 칸짜리 요청이다. 시작 직후 같은 프레임의
	// 페이드(-1 = 현재 볼륨에서 시작)가 그 칸을 덮어쓰면, 아직 처리되지 않은 페이더의 현재 볼륨 1.0에서 시작해 원래 크기로 튄다.
	// 시작 전의 소리는 오디오 스레드가 처리하지 않으므로 페이더를 직접 정한다.
	ma_fader_set_fade(&sound.engineNode.fader, options.volume, options.volume, 0);
	SetLooping(options.isLooping);
	ma_sound_set_pitch(&sound, options.pitch);
}

bool PlayingSound::InitializeSound(ma_engine& engine, ma_uint32 soundFlags)
{
	if (!IsAssetUsable(clip) || isBufferInitialized) { return false; }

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

	// 가장 가까운 청취자를 고르는 기본 동작 대신 묶음의 청취자로 고정한다. 다른 World의 청취자로 들리지 않게 하기 위해서다.
	ma_sound_set_pinned_listener_index(&sound, listenerIndex);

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
