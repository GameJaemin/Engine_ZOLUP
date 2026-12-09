#include "AudioListenerComponent.h"

#include "GameObject.h"
#include "World.h"

void AudioListenerComponent::BeginPlay()
{
	Component::BeginPlay();
	if (GameObject* owner = GetGameObject()) { owner->GetWorld().RegisterAudioListener(this); }
}

void AudioListenerComponent::EndPlay()
{
	if (GameObject* owner = GetGameObject()) { owner->GetWorld().UnregisterAudioListener(this); }
	Component::EndPlay();
}
