#include "AudioComponent.h"

#include "Audio/AudioSystem.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "GameObject.h"
#include "World.h"

#include <optional>
#include <utility>

AudioComponent::AudioComponent()
{
	primaryTick.canEverTick = true;
}

AudioComponent::~AudioComponent()
{
	// World와 소속 객체는 컴포넌트보다 늦게 파괴되므로 여기서 AudioSystem을 꺼낼 수 있다.
	StopAll();
}

void AudioComponent::SetClip(std::shared_ptr<const AudioClip> newClip)
{
	clip = std::move(newClip);
}

bool AudioComponent::SetVolume(float newVolume)
{
	if (!AudioSystem::IsValidVolume(newVolume)) { return false; }

	volume = newVolume;
	AudioSystem* audioSystem = FindAudioSystem();
	if (audioSystem == nullptr) { return true; }

	// 끝난 재생의 ID는 false를 반환하고, Tick에서 정리된다.
	for (const SoundID soundID : soundIDs)
	{
		audioSystem->SetSoundVolume(soundID, volume);
	}
	return true;
}

void AudioComponent::SetLooping(bool newIsLooping)
{
	isLooping = newIsLooping;
	AudioSystem* audioSystem = FindAudioSystem();
	if (audioSystem == nullptr) { return; }

	// 끝난 재생의 ID는 false를 반환하고, Tick에서 정리된다.
	for (const SoundID soundID : soundIDs)
	{
		audioSystem->SetSoundLooping(soundID, isLooping);
	}
}

bool AudioComponent::Play()
{
	GameObject* owner = GetGameObject();
	// 꺼진 객체는 재생하지 않는다.
	if (!clip || !IsOwnerActive()) { return false; }

	AudioSystem* audioSystem = owner->GetWorld().GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return false; }

	const std::optional<SoundID> newSoundID = audioSystem->PlaySoundAtLocation(clip, transform->GetWorldPosition(), { .volume = volume, .isLooping = isLooping });
	if (!newSoundID.has_value()) { return false; }

	soundIDs.push_back(*newSoundID);
	return true;
}

void AudioComponent::StopAll()
{
	AudioSystem* audioSystem = FindAudioSystem();
	if (audioSystem != nullptr)
	{
		for (const SoundID soundID : soundIDs)
		{
			audioSystem->StopSound(soundID);
		}
	}
	soundIDs.clear();
}

void AudioComponent::Tick(float)
{
	if (soundIDs.empty()) { return; }

	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	AudioSystem* audioSystem = owner->GetWorld().GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return; }

	const Vector3 position = transform->GetWorldPosition();
	auto iterator = soundIDs.begin();
	while (iterator != soundIDs.end())
	{
		// 목록에 없으면 재생이 끝나 AudioSystem이 정리한 것이다.
		if (!audioSystem->SetSoundLocation(*iterator, position))
		{
			iterator = soundIDs.erase(iterator);
			continue;
		}

		++iterator;
	}
}

AudioSystem* AudioComponent::FindAudioSystem()
{
	GameObject* owner = GetGameObject();
	return owner != nullptr ? owner->GetWorld().GetAudioSystem() : nullptr;
}
