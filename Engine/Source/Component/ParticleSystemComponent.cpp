#include "ParticleSystemComponent.h"

#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <utility>

ParticleSystemComponent::~ParticleSystemComponent()
{
	if (registeredRenderScene != nullptr)
	{
		registeredRenderScene->RemoveParticleSystemComponent(this);
	}
}

void ParticleSystemComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	RenderScene& scene = owner->GetWorld().GetRenderScene();
	scene.AddParticleSystemComponent(this);
	registeredRenderScene = &scene;
}

void ParticleSystemComponent::SetEmitting(bool emitting)
{
	isEmitting = emitting;
}

void ParticleSystemComponent::SetEffect(std::shared_ptr<const ParticleEffect> newEffect)
{
	effect = std::move(newEffect);
}
