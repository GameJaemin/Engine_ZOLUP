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
	Stop();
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
	// 끝난 재생이면 false를 반환하고, Tick에서 비워진다.
	if (audioSystem != nullptr && soundID.has_value()) { audioSystem->SetSoundVolume(*soundID, volume); }
	return true;
}

void AudioComponent::SetLooping(bool newIsLooping)
{
	isLooping = newIsLooping;
	AudioSystem* audioSystem = FindAudioSystem();
	// 끝난 재생이면 false를 반환하고, Tick에서 비워진다.
	if (audioSystem != nullptr && soundID.has_value()) { audioSystem->SetSoundLooping(*soundID, isLooping); }
}

bool AudioComponent::SetPitch(float newPitch)
{
	if (!AudioSystem::IsValidPitch(newPitch)) { return false; }

	pitch = newPitch;
	return true;
}

bool AudioComponent::SetAttenuation(const SoundAttenuation& newAttenuation)
{
	if (!AudioSystem::IsValidAttenuation(newAttenuation)) { return false; }

	attenuation = newAttenuation;
	return true;
}

void AudioComponent::BeginPlay()
{
	Component::BeginPlay();
	if (autoPlay) { Play(); }
}

bool AudioComponent::Play()
{
	// 재생할 수 없어도 먼저 멈춘다. Unreal의 PlayInternal도 클립 유무와 관계없이 먼저 멈춘다.
	Stop();

	GameObject* owner = GetGameObject();
	// 꺼진 객체는 재생하지 않는다.
	if (!clip || !IsOwnerActive()) { return false; }

	World& world = owner->GetWorld();
	AudioSystem* audioSystem = world.GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return false; }

	// World의 묶음으로 재생해 World가 멈추거나 파괴될 때 함께 멈추고 정리되게 한다.
	const std::optional<SoundID> newSoundID = audioSystem->PlaySoundAtLocation(clip, transform->GetWorldPosition(), { .volume = volume, .isLooping = isLooping, .pitch = pitch, .group = world.GetSoundGroup() }, attenuation);
	if (!newSoundID.has_value()) { return false; }

	soundID = *newSoundID;
	return true;
}

bool AudioComponent::PlayOneShotAtOwnerLocation()
{
	if (!clip || !IsOwnerActive()) { return false; }

	GameObject* owner = GetGameObject();
	World& world = owner->GetWorld();
	AudioSystem* audioSystem = world.GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return false; }

	const SoundPlayOptions options{ .volume = volume, .pitch = pitch, .group = world.GetSoundGroup() };
	return audioSystem->PlaySoundAtLocation(clip, transform->GetWorldPosition(), options, attenuation).has_value();
}

void AudioComponent::Stop()
{
	if (!soundID.has_value()) { return; }

	if (AudioSystem* audioSystem = FindAudioSystem()) { audioSystem->StopSound(*soundID); }
	soundID.reset();
}

bool AudioComponent::IsPlaying() const
{
	if (!soundID.has_value()) { return false; }

	const GameObject* owner = GetGameObject();
	const AudioSystem* audioSystem = owner != nullptr ? owner->GetWorld().GetAudioSystem() : nullptr;
	return audioSystem != nullptr && audioSystem->IsSoundPlaying(*soundID);
}

void AudioComponent::Tick(float)
{
	if (!soundID.has_value()) { return; }

	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	AudioSystem* audioSystem = owner->GetWorld().GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return; }

	// 실패하면 재생이 끝나 AudioSystem이 정리한 것이다.
	if (!audioSystem->SetSoundLocation(*soundID, transform->GetWorldPosition())) { soundID.reset(); }
}

AudioSystem* AudioComponent::FindAudioSystem()
{
	GameObject* owner = GetGameObject();
	return owner != nullptr ? owner->GetWorld().GetAudioSystem() : nullptr;
}
