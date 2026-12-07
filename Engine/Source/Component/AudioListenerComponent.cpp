#include "AudioListenerComponent.h"

#include "Audio/AudioSystem.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Matrix4x4.h"
#include "Core/Math/Transform.h"
#include "Core/Math/Vector3.h"
#include "GameObject.h"
#include "World.h"

AudioListenerComponent::AudioListenerComponent()
{
	primaryTick.canEverTick = true;
}

void AudioListenerComponent::Tick(float)
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	AudioSystem* audioSystem = owner->GetWorld().GetAudioSystem();
	const TransformComponent* transform = owner->GetComponent<TransformComponent>();
	if (audioSystem == nullptr || transform == nullptr) { return; }

	const Transform worldTransform = transform->GetWorldTransform();
	const Matrix4x4 rotation = Matrix4x4::CreateFromQuaternion(worldTransform.rotation);
	// 행 벡터 기준이라 세 번째 행이 로컬 +Z(정면), 두 번째 행이 로컬 +Y(위)를 회전한 결과다.
	const Vector3 forward{ rotation.m[2][0], rotation.m[2][1], rotation.m[2][2] };
	const Vector3 up{ rotation.m[1][0], rotation.m[1][1], rotation.m[1][2] };
	audioSystem->SetListenerPose(worldTransform.position, forward, up);
}
