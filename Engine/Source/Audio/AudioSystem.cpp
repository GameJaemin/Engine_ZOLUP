#include "AudioSystem.h"

#include "Core/Log.h"
#include "Core/Math/Vector3.h"
#include "PlayingSound.h"

#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

namespace
{
	constexpr float centimetersToMeters = 0.01f;

	// 장치에 여는 청취자 수다. 0번은 묶음 없는 재생용이고, 1번부터 묶음에 준다.
	constexpr std::uint32_t ListenerCount = 4;
	static_assert(ListenerCount <= MA_ENGINE_MAX_LISTENERS, "miniaudio가 지원하는 청취자 수를 넘는다.");
	constexpr std::uint32_t UngroupedListenerIndex = 0;

	/** 엔진의 월드 위치(cm, +Z 정면)를 miniaudio 위치(m, -Z 정면)로 변환한다. */
	Vector3 ToAudioPosition(const Vector3& position)
	{
		return Vector3{ position.x * centimetersToMeters, position.y * centimetersToMeters, -position.z * centimetersToMeters };
	}

	/** 페이드 시간(초)을 miniaudio가 받는 밀리초로 바꾼다. 정수 변환이 넘치지 않도록 32비트 최대값으로 제한한다. */
	ma_uint64 ToFadeMilliseconds(float fadeSeconds)
	{
		constexpr double maxFadeMilliseconds = std::numeric_limits<ma_uint32>::max();
		const double fadeMilliseconds = static_cast<double>(fadeSeconds) * 1000.0;
		return static_cast<ma_uint64>(std::min(fadeMilliseconds, maxFadeMilliseconds));
	}
}

bool AudioSystem::IsValidVolume(float volume)
{
	return std::isfinite(volume) && volume >= 0.0f;
}

bool AudioSystem::IsValidPitch(float pitch)
{
	return std::isfinite(pitch) && pitch > 0.0f;
}

bool AudioSystem::IsValidAttenuation(const SoundAttenuation& attenuation)
{
	if (!std::isfinite(attenuation.minDistanceCm) || attenuation.minDistanceCm <= 0.0f) { return false; }
	if (!std::isfinite(attenuation.maxDistanceCm) || attenuation.maxDistanceCm < 0.0f) { return false; }
	if (!std::isfinite(attenuation.volumeAtMaxDistance) || attenuation.volumeAtMaxDistance < 0.0f || attenuation.volumeAtMaxDistance > 1.0f) { return false; }
	return attenuation.maxDistanceCm == 0.0f || attenuation.maxDistanceCm > attenuation.minDistanceCm;
}

AudioSystem::AudioSystem() = default;

AudioSystem::~AudioSystem()
{
	Shutdown();
}

bool AudioSystem::Initialize()
{
	if (audioEngine)
	{
		Log::Write(LogLevel::Error, "Audio", "Audio engine is already initialized");
		return false;
	}

	std::unique_ptr<ma_engine> newAudioEngine = std::make_unique<ma_engine>();
	// 기본 설정은 기본 출력 장치와 그 장치의 채널 수, 샘플 레이트를 사용한다. 묶음마다 청취자를 따로 두기 위해 청취자 수만 바꾼다.
	ma_engine_config config = ma_engine_config_init();
	config.listenerCount = ListenerCount;
	const ma_result result = ma_engine_init(&config, newAudioEngine.get());
	if (result != MA_SUCCESS)
	{
		Log::Write(LogLevel::Error, "Audio", std::format("Failed to initialize audio engine: {}", ma_result_description(result)));
		return false;
	}

	// 장치를 열기 전에 정한 전체 볼륨을 적용한다.
	ma_engine_set_volume(newAudioEngine.get(), masterVolume);
	audioEngine = std::move(newAudioEngine);
	Log::Write(LogLevel::Info, "Audio", "Audio engine initialized");
	return true;
}

void AudioSystem::Shutdown()
{
	if (!audioEngine) { return; }

	// 재생 객체를 해제할 때는 오디오 엔진이 살아 있어야 한다.
	playingSounds.clear();
	ma_engine_uninit(audioEngine.get());
	audioEngine.reset();
	Log::Write(LogLevel::Info, "Audio", "Audio engine shut down");
}

bool AudioSystem::SetMasterVolume(float volume)
{
	if (!IsValidVolume(volume)) { return false; }

	masterVolume = volume;
	if (audioEngine) { ma_engine_set_volume(audioEngine.get(), masterVolume); }
	return true;
}

std::optional<SoundID> AudioSystem::PlaySound2D(std::shared_ptr<const AudioClip> clip, const SoundPlayOptions& options)
{
	if (!audioEngine || !clip || nextSoundID == 0 || !IsValidVolume(options.volume) || !IsValidPitch(options.pitch)) { return std::nullopt; }

	const SoundID soundID{ nextSoundID };
	std::unique_ptr<PlayingSound> sound = std::make_unique<PlayingSound>(std::move(clip), soundID, options.group, GetListenerIndex(options.group));
	if (!sound->Start(*audioEngine, options, IsSoundGroupPaused(options.group))) { return std::nullopt; }

	playingSounds.push_back(std::move(sound));
	++nextSoundID;
	return soundID;
}

std::optional<SoundID> AudioSystem::PlaySoundAtLocation(std::shared_ptr<const AudioClip> clip, const Vector3& position, const SoundPlayOptions& options, const SoundAttenuation& attenuation)
{
	if (!audioEngine || !clip || nextSoundID == 0 || !IsValidVolume(options.volume) || !IsValidPitch(options.pitch) || !IsValidAttenuation(attenuation)) { return std::nullopt; }

	const float minDistanceMeters = attenuation.minDistanceCm * centimetersToMeters;
	const float maxDistanceMeters = attenuation.maxDistanceCm * centimetersToMeters;

	const Vector3 audioPosition = ToAudioPosition(position);
	const SoundID soundID{ nextSoundID };
	std::unique_ptr<PlayingSound> sound = std::make_unique<PlayingSound>(std::move(clip), soundID, options.group, GetListenerIndex(options.group));
	if (!sound->Start(*audioEngine, audioPosition, minDistanceMeters, maxDistanceMeters, attenuation.volumeAtMaxDistance, options, IsSoundGroupPaused(options.group))) { return std::nullopt; }

	playingSounds.push_back(std::move(sound));
	++nextSoundID;
	return soundID;
}

bool AudioSystem::IsSoundPlaying(SoundID soundID) const
{
	for (const std::unique_ptr<PlayingSound>& sound : playingSounds)
	{
		if (sound->GetSoundID() == soundID) { return !sound->HasEnded(); }
	}

	return false;
}

void AudioSystem::StopSound(SoundID soundID)
{
	for (auto iterator = playingSounds.begin(); iterator != playingSounds.end(); ++iterator)
	{
		if ((*iterator)->GetSoundID() != soundID) { continue; }

		// 소멸자가 ma_sound_uninit으로 재생을 멈추고 자원을 해제한다.
		playingSounds.erase(iterator);
		return;
	}
}

bool AudioSystem::SetSoundLocation(SoundID soundID, const Vector3& position)
{
	for (const std::unique_ptr<PlayingSound>& sound : playingSounds)
	{
		if (sound->GetSoundID() != soundID) { continue; }

		sound->SetPosition(ToAudioPosition(position));
		return true;
	}

	return false;
}

bool AudioSystem::SetSoundVolume(SoundID soundID, float volume)
{
	return FadeSoundVolume(soundID, volume, 0.0f);
}

bool AudioSystem::FadeSoundVolume(SoundID soundID, float volume, float fadeSeconds)
{
	if (!IsValidVolume(volume)) { return false; }
	if (!std::isfinite(fadeSeconds) || fadeSeconds < 0.0f) { return false; }

	PlayingSound* sound = FindPlayingSound(soundID);
	if (!sound) { return false; }

	return sound->SetVolume(volume, ToFadeMilliseconds(fadeSeconds));
}

bool AudioSystem::SetSoundLooping(SoundID soundID, bool isLooping)
{
	PlayingSound* sound = FindPlayingSound(soundID);
	if (!sound) { return false; }

	return sound->SetLooping(isLooping);
}

SoundGroupID AudioSystem::CreateSoundGroup()
{
	// 다 쓰면 묶음 없음을 돌려준다. 그 재생은 묶음 멈춤의 영향을 받지 않는다.
	if (nextSoundGroupID == 0) { return SoundGroupID{}; }

	SoundGroupState state{ .id = SoundGroupID{ nextSoundGroupID++ } };
	// 다른 묶음이 쓰지 않는 가장 작은 청취자 번호를 준다.
	for (std::uint32_t index = UngroupedListenerIndex + 1; index < ListenerCount; ++index)
	{
		const bool isUsed = std::any_of(soundGroups.begin(), soundGroups.end(), [index](const SoundGroupState& group) { return group.listenerIndex == index; });
		if (!isUsed)
		{
			state.listenerIndex = index;
			break;
		}
	}

	if (state.listenerIndex == UngroupedListenerIndex)
	{
		Log::Write(LogLevel::Warning, "Audio", "No free audio listener; sound group shares the default listener");
	}
	else
	{
		// 이전 묶음이 남긴 위치로 첫 프레임이 들리지 않게 원점, 기본 방향으로 되돌린다.
		SetListenerPoseAt(state.listenerIndex, Vector3{ 0.0f, 0.0f, 0.0f }, Vector3{ 0.0f, 0.0f, 1.0f }, Vector3{ 0.0f, 1.0f, 0.0f });
	}

	soundGroups.push_back(state);
	return state.id;
}

void AudioSystem::ReleaseSoundGroup(SoundGroupID group)
{
	if (group == SoundGroupID{}) { return; }

	// 소멸자가 ma_sound_uninit으로 재생을 멈추고 자원을 해제한다.
	std::erase_if(playingSounds, [group](const std::unique_ptr<PlayingSound>& sound) { return sound->GetGroup() == group; });
	// 청취자 번호도 함께 돌려줘 다음 묶음이 쓸 수 있게 한다.
	std::erase_if(soundGroups, [group](const SoundGroupState& state) { return state.id == group; });
}

void AudioSystem::SetSoundGroupPaused(SoundGroupID group, bool isPaused)
{
	SoundGroupState* state = FindSoundGroup(group);
	// 상태가 그대로면 재생 목록을 돌지 않는다. 매 프레임 불러도 된다.
	if (state == nullptr || state->isPaused == isPaused) { return; }

	state->isPaused = isPaused;
	for (const std::unique_ptr<PlayingSound>& sound : playingSounds)
	{
		if (sound->GetGroup() == group) { sound->SetPaused(isPaused); }
	}
}

void AudioSystem::SetSoundGroupListenerPose(SoundGroupID group, const Vector3& position, const Vector3& forward, const Vector3& up)
{
	const SoundGroupState* state = FindSoundGroup(group);
	if (state == nullptr) { return; }

	SetListenerPoseAt(state->listenerIndex, position, forward, up);
}

void AudioSystem::SetListenerPose(const Vector3& position, const Vector3& forward, const Vector3& up)
{
	SetListenerPoseAt(UngroupedListenerIndex, position, forward, up);
}

void AudioSystem::SetListenerPoseAt(std::uint32_t listenerIndex, const Vector3& position, const Vector3& forward, const Vector3& up)
{
	if (!audioEngine) { return; }

	const Vector3 audioPosition = ToAudioPosition(position);
	ma_engine_listener_set_position(audioEngine.get(), listenerIndex, audioPosition.x, audioPosition.y, audioPosition.z);

	// 엔진의 정면은 +Z이고 miniaudio의 기본 정면은 -Z다.
	ma_engine_listener_set_direction(audioEngine.get(), listenerIndex, forward.x, forward.y, -forward.z);
	ma_engine_listener_set_world_up(audioEngine.get(), listenerIndex, up.x, up.y, -up.z);
}

void AudioSystem::Update()
{
	auto iterator = playingSounds.begin();
	while (iterator != playingSounds.end())
	{
		if ((*iterator)->HasEnded())
		{
			iterator = playingSounds.erase(iterator);
			continue;
		}

		++iterator;
	}
}

PlayingSound* AudioSystem::FindPlayingSound(SoundID soundID)
{
	for (const std::unique_ptr<PlayingSound>& sound : playingSounds)
	{
		if (sound->GetSoundID() == soundID) { return sound.get(); }
	}

	return nullptr;
}

const AudioSystem::SoundGroupState* AudioSystem::FindSoundGroup(SoundGroupID group) const
{
	if (group == SoundGroupID{}) { return nullptr; }

	const auto found = std::find_if(soundGroups.begin(), soundGroups.end(), [group](const SoundGroupState& state) { return state.id == group; });
	return found != soundGroups.end() ? &*found : nullptr;
}

AudioSystem::SoundGroupState* AudioSystem::FindSoundGroup(SoundGroupID group)
{
	if (group == SoundGroupID{}) { return nullptr; }

	const auto found = std::find_if(soundGroups.begin(), soundGroups.end(), [group](const SoundGroupState& state) { return state.id == group; });
	return found != soundGroups.end() ? &*found : nullptr;
}

bool AudioSystem::IsSoundGroupPaused(SoundGroupID group) const
{
	// 묶음 없음은 멈추지 않는다.
	const SoundGroupState* state = FindSoundGroup(group);
	return state != nullptr && state->isPaused;
}

std::uint32_t AudioSystem::GetListenerIndex(SoundGroupID group) const
{
	const SoundGroupState* state = FindSoundGroup(group);
	return state != nullptr ? state->listenerIndex : UngroupedListenerIndex;
}
