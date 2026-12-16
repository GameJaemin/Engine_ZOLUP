#include "ParticleSystemComponent.h"

#include "Component/AudioComponent.h"
#include "Component/TransformComponent.h"
#include "GameObject.h"
#include "Renderer/RenderScene.h"
#include "World.h"

#include <cmath>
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
	isActive = autoActivate;
}

void ParticleSystemComponent::SetEffect(std::shared_ptr<const ParticleEffect> newEffect)
{
	if (newEffect == effect) { return; }

	effect = std::move(newEffect);
	// 이전 효과의 파티클과 Burst 대기가 새 효과로 이어지지 않게 한다.
	if (registeredRenderScene != nullptr) { registeredRenderScene->ResetParticleSimulation(this); }
}

void ParticleSystemComponent::SetBurstSource(ParticleSystemComponent* source)
{
	if (burstSource.Get() == source) { return; }
	burstSource = WeakObjectPtr<ParticleSystemComponent>(source);
	if (registeredRenderScene != nullptr) { registeredRenderScene->ResetParticleSimulation(this); }
}

ParticleSystemComponent* ParticleSystemComponent::GetBurstSource() const
{
	return burstSource.Get();
}

void ParticleSystemComponent::SetBurstPoints(std::vector<TransformComponent*> newPoints)
{
	burstPoints.assign(newPoints.begin(), newPoints.end());
}

std::vector<TransformComponent*> ParticleSystemComponent::GetBurstPoints() const
{
	std::vector<TransformComponent*> result;
	result.reserve(burstPoints.size());
	for (const WeakObjectPtr<TransformComponent>& point : burstPoints) { result.push_back(point.Get()); }
	return result;
}

void ParticleSystemComponent::SetFloorBouncePlane(TransformComponent* plane)
{
	floorBouncePlane = WeakObjectPtr<TransformComponent>(plane);
}

TransformComponent* ParticleSystemComponent::GetFloorBouncePlane() const
{
	return floorBouncePlane.Get();
}

bool ParticleSystemComponent::SetFloorBounceRestitution(float restitution)
{
	if (!std::isfinite(restitution) || restitution < 0.0f || restitution > 1.0f) { return false; }

	floorBounceRestitution = restitution;
	return true;
}

bool ParticleSystemComponent::SetFloorBounceFriction(float friction)
{
	if (!std::isfinite(friction) || friction < 0.0f) { return false; }

	floorBounceFriction = friction;
	return true;
}

void ParticleSystemComponent::PlayBurstAudio()
{
	if (!playAudioOnBurst || !HasBegunPlay() || !IsOwnerActive()) { return; }
	if (AudioComponent* audio = GetGameObject()->GetComponent<AudioComponent>())
	{
		audio->PlayOneShotAtOwnerLocation();
	}
}
