#include "ColliderComponent.h"

#include "Component/RigidBodyComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Transform.h"
#include "GameObject.h"
#include "World.h"

#include <cassert>
#include <type_traits>
#include <utility>
#include <variant>

namespace
{
	bool IsSameVector(const Vector3& a, const Vector3& b)
	{
		return a.x == b.x && a.y == b.y && a.z == b.z;
	}

	bool IsSameShapeValue(const PhysicsBoxShape& a, const PhysicsBoxShape& b)
	{
		return IsSameVector(a.halfExtentsCm, b.halfExtentsCm);
	}

	bool IsSameShapeValue(const PhysicsCapsuleShape& a, const PhysicsCapsuleShape& b)
	{
		return a.radiusCm == b.radiusCm && a.halfHeightCm == b.halfHeightCm;
	}

	/** 중심, 모양 종류와 크기가 모두 같으면 true다. */
	bool IsSameShape(const PhysicsShapeSettings& a, const PhysicsShapeSettings& b)
	{
		if (!IsSameVector(a.centerCm, b.centerCm)) { return false; }
		return std::visit([](const auto& shapeA, const auto& shapeB)
		{
			if constexpr (std::is_same_v<std::decay_t<decltype(shapeA)>, std::decay_t<decltype(shapeB)>>) { return IsSameShapeValue(shapeA, shapeB); }
			else { return false; }
		}, a.shape, b.shape);
	}

	/** 같은 Transform에서 계산한 설정은 같은 값이 나오므로 성분을 정확히 비교한다. */
	bool IsSameSettings(const PhysicsBodySettings& a, const PhysicsBodySettings& b)
	{
		return IsSameVector(a.positionCm, b.positionCm) &&
			a.rotation.x == b.rotation.x && a.rotation.y == b.rotation.y && a.rotation.z == b.rotation.z && a.rotation.w == b.rotation.w &&
			IsSameShape(a.shape, b.shape);
	}
}

ColliderComponent::ColliderComponent()
{
	// 엔진 프리셋이라 항상 있다.
	const bool applied = SetCollisionPreset("BlockAll");
	assert(applied);
	(void)applied;
}

ColliderComponent::~ColliderComponent()
{
	// World가 충돌 컴포넌트보다 늦게 물리 씬을 소멸시킨다.
	// 소유 객체가 소멸하는 중일 수 있으므로 겹침 끝은 알리지 않는다. 플레이 중에는 EndPlay가 먼저 바디를 해제하고 알린다.
	if (registeredBodyID.has_value())
	{
		registeredPhysicsScene->RemoveBody(*registeredBodyID, false);
	}
	if (registeredPhysicsScene != nullptr)
	{
		registeredPhysicsScene->RemoveColliderComponent(this);
	}
}

void ColliderComponent::EndPlay()
{
	// 객체가 온전한 지금 바디를 해제해야 겹침 끝을 알릴 때 상대가 이 객체를 읽을 수 있다.
	UnregisterStaticBody();
	Component::EndPlay();
}

void ColliderComponent::OnRegister()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr) { return; }

	JoltPhysicsScene& scene = owner->GetWorld().GetPhysicsScene();
	scene.AddColliderComponent(this);
	registeredPhysicsScene = &scene;
}

bool ColliderComponent::SyncStaticBody()
{
	GameObject* owner = GetGameObject();
	if (owner == nullptr || registeredPhysicsScene == nullptr) { return true; }
	// 부착은 월드 등록보다 먼저 일어날 수 있고, 삭제 예정 객체는 실제 소멸 때 바디를 해제한다.
	if (owner->IsPendingDestroy() || !owner->GetWorld().ContainsGameObject(owner)) { return true; }

	// 꺼진 객체는 어떤 종류의 바디도 두지 않는다. 겹쳐 있던 상대에게 끝을 알린다.
	if (!IsOwnerActive())
	{
		UnregisterStaticBody();
		return true;
	}

	const RigidBodyComponent* rigidBody = owner->GetComponent<RigidBodyComponent>();
	if (rigidBody != nullptr && rigidBody->IsSimulatingPhysics())
	{
		// 동적 바디는 SyncDynamicBody가 만든다. 정적 바디나 센서 바디만 비운다.
		if (!HasDynamicBody()) { UnregisterStaticBody(); }
		return true;
	}

	if (UsesKinematicBody())
	{
		const PhysicsBodySettings settings = MakeBodySettings(owner->GetComponent<TransformComponent>()->GetWorldTransform());
		// 위치와 회전은 MoveKinematicBody가 매번 넣으므로 모양이 같으면 다시 만들지 않는다. 실패한 모양도 다시 시도하지 않는다.
		if (lastStaticBodySettings.has_value() && IsSameShape(lastStaticBodySettings->shape, settings.shape)) { return true; }

		UnregisterStaticBody();
		lastStaticBodySettings = settings;
		const std::optional<PhysicsBodyID> bodyID = registeredPhysicsScene->AddBody(settings, PhysicsBodyKind::Kinematic, this);
		if (!bodyID.has_value()) { return false; }

		registeredBodyID = bodyID;
		registeredBodyKind = PhysicsBodyKind::Kinematic;
		return true;
	}

	const CollisionResponse strongest = GetStrongestResponse();
	if (strongest == CollisionResponse::Ignore)
	{
		// 어떤 채널에도 반응하지 않으면 바디가 필요 없다.
		UnregisterStaticBody();
		return true;
	}

	const PhysicsBodySettings settings = MakeBodySettings(owner->GetComponent<TransformComponent>()->GetWorldTransform());
	// 바디가 있거나 이미 실패한 입력이면 다시 시도하지 않는다.
	if (lastStaticBodySettings.has_value() && IsSameSettings(*lastStaticBodySettings, settings)) { return true; }

	const PhysicsBodyKind kind = strongest == CollisionResponse::Overlap ? PhysicsBodyKind::Sensor : PhysicsBodyKind::Static;
	// 센서는 모양이 그대로면 옮기기만 한다. 다시 만들면 겹쳐 있던 상대에게 끝과 시작이 다시 간다.
	if (kind == PhysicsBodyKind::Sensor && registeredBodyID.has_value() && registeredBodyKind == PhysicsBodyKind::Sensor &&
		lastStaticBodySettings.has_value() &&
		IsSameShape(lastStaticBodySettings->shape, settings.shape) &&
		registeredPhysicsScene->SetBodyPose(*registeredBodyID, PhysicsBodyPose{ settings.positionCm, settings.rotation }))
	{
		lastStaticBodySettings = settings;
		return true;
	}

	UnregisterStaticBody();
	lastStaticBodySettings = settings;
	const std::optional<PhysicsBodyID> bodyID = registeredPhysicsScene->AddBody(settings, kind, this);
	if (!bodyID.has_value()) { return false; }

	registeredBodyID = bodyID;
	registeredBodyKind = kind;
	return true;
}

bool ColliderComponent::SyncDynamicBody()
{
	if (HasDynamicBody()) { return true; }

	GameObject* owner = GetGameObject();
	if (owner == nullptr || registeredPhysicsScene == nullptr) { return false; }
	if (owner->IsPendingDestroy() || owner->GetParent() != nullptr || !owner->GetWorld().ContainsGameObject(owner)) { return false; }

	const RigidBodyComponent* rigidBody = owner->GetComponent<RigidBodyComponent>();
	if (rigidBody == nullptr || !rigidBody->IsSimulatingPhysics()) { return false; }

	// 콜라이더가 여럿이면 어느 것으로 바디를 만들지 정할 수 없다.
	for (const std::unique_ptr<Component>& component : owner->GetComponents())
	{
		const auto* other = dynamic_cast<const ColliderComponent*>(component.get());
		if (other != nullptr && other != this) { return false; }
	}

	UnregisterStaticBody();
	// 루트 객체이므로 부모 기준 Transform이 곧 월드 Transform이다.
	const PhysicsBodySettings settings = MakeBodySettings(owner->GetComponent<TransformComponent>()->GetTransform());
	const std::optional<PhysicsBodyID> bodyID = registeredPhysicsScene->AddBody(settings, PhysicsBodyKind::Dynamic, this);
	if (!bodyID.has_value()) { return false; }

	registeredBodyID = bodyID;
	registeredBodyKind = PhysicsBodyKind::Dynamic;
	return true;
}

void ColliderComponent::UnregisterStaticBody()
{
	lastStaticBodySettings.reset();
	if (!registeredBodyID.has_value()) { return; }

	registeredPhysicsScene->RemoveBody(*registeredBodyID, true);
	registeredBodyID.reset();
}

void ColliderComponent::ApplyPhysicsPose(const PhysicsBodyPose& pose)
{
	GameObject* owner = GetGameObject();
	// 바디의 월드 위치와 회전은 루트 객체의 Transform에 직접 적용할 수 있다.
	if (owner == nullptr || owner->IsPendingDestroy() || owner->GetParent() != nullptr) { return; }

	TransformComponent* component = owner->GetComponent<TransformComponent>();
	Transform transform = component->GetTransform();
	transform.position = pose.positionCm;
	transform.rotation = pose.rotation;
	component->SetTransform(transform);
}

std::optional<PhysicsMoveResult> ColliderComponent::MoveKinematicBody(const Vector3& velocityCmPerSecond, float deltaTime, const PhysicsMoveSettings& settings)
{
	GameObject* owner = GetGameObject();
	// 바디의 월드 위치는 루트 객체의 Transform에 직접 쓸 수 있다.
	if (owner == nullptr || owner->IsPendingDestroy() || owner->GetParent() != nullptr) { return std::nullopt; }
	// 게임의 Tick은 물리 갱신의 바디 준비보다 먼저 돌므로 첫 이동 전에 바디를 만든다.
	if (!registeredBodyID.has_value()) { (void)SyncStaticBody(); }
	if (!registeredBodyID.has_value() || registeredBodyKind != PhysicsBodyKind::Kinematic) { return std::nullopt; }

	TransformComponent* component = owner->GetComponent<TransformComponent>();
	Transform transform = component->GetTransform();
	const std::optional<PhysicsMoveResult> result = registeredPhysicsScene->MoveBody(*registeredBodyID,
		PhysicsBodyPose{ transform.position, transform.rotation }, velocityCmPerSecond, deltaTime, settings);
	if (!result.has_value()) { return std::nullopt; }

	transform.position = result->positionCm;
	component->SetTransform(transform);
	return result;
}

PhysicsBodySettings ColliderComponent::MakeBodySettings(const Transform& bodyTransform) const
{
	return PhysicsBodySettings{
		.positionCm = bodyTransform.position,
		.rotation = bodyTransform.rotation,
		.shape = MakeScaledShape(bodyTransform.scale)
	};
}

bool ColliderComponent::SetCollisionChannel(CollisionChannel newChannel)
{
	if (!CollisionProfile::Get().IsChannelDefined(newChannel)) { return false; }
	if (collisionChannel == newChannel) { return true; }

	collisionChannel = newChannel;
	collisionPresetName = CustomCollisionPresetName;
	return true;
}

bool ColliderComponent::SetCollisionPreset(std::string_view name)
{
	// 프리셋은 시작할 때 정의한 뒤로 바뀌지 않으므로 이름이 같으면 값도 같다.
	if (collisionPresetName == name && name != CustomCollisionPresetName) { return true; }

	const CollisionProfile& profile = CollisionProfile::Get();
	const CollisionPreset* preset = profile.FindPreset(name);
	if (preset == nullptr) { return false; }

	CollisionResponseContainer responses = profile.MakeDefaultResponses();
	for (const ChannelResponse& custom : preset->customResponses)
	{
		responses.SetResponse(custom.channel, custom.response);
	}

	collisionChannel = preset->channel;
	collisionResponses = responses;
	collisionPresetName = preset->name;
	// 바디 종류가 달라질 수 있으므로 비워 두고 다음 SyncStaticBody에서 맞는 종류로 다시 만든다.
	UnregisterStaticBody();
	return true;
}

void ColliderComponent::SetCustomCollision(CollisionChannel channel, const std::vector<ChannelResponse>& customResponses)
{
	const CollisionProfile& profile = CollisionProfile::Get();
	assert(profile.IsChannelDefined(channel));

	CollisionResponseContainer responses = profile.MakeDefaultResponses();
	for (const ChannelResponse& custom : customResponses)
	{
		assert(profile.IsChannelDefined(custom.channel));
		responses.SetResponse(custom.channel, custom.response);
	}

	collisionChannel = channel;
	collisionResponses = responses;
	collisionPresetName = CustomCollisionPresetName;
	// 바디 종류가 달라질 수 있으므로 비워 두고 다음 SyncStaticBody에서 맞는 종류로 다시 만든다.
	UnregisterStaticBody();
}

bool ColliderComponent::SetResponseToChannel(CollisionChannel channel, CollisionResponse response)
{
	if (!CollisionProfile::Get().IsChannelDefined(channel)) { return false; }
	if (response > CollisionResponse::Block) { return false; }
	if (collisionResponses.GetResponse(channel) == response) { return true; }

	collisionResponses.SetResponse(channel, response);
	collisionPresetName = CustomCollisionPresetName;
	// 바디 종류가 달라질 수 있으므로 비워 두고 다음 SyncStaticBody에서 맞는 종류로 다시 만든다.
	UnregisterStaticBody();
	return true;
}

CollisionResponse ColliderComponent::GetStrongestResponse() const
{
	CollisionResponse strongest = CollisionResponse::Ignore;
	// 정의되지 않은 칸은 생성할 때 Ignore이고 setter가 거절하므로 바디 종류에 영향이 없다.
	for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
	{
		const CollisionResponse response = collisionResponses.GetResponse(static_cast<CollisionChannel>(index));
		if (response > strongest) { strongest = response; }
	}
	return strongest;
}

bool ColliderComponent::BindBeginOverlap(std::function<void(const OverlapInfo&)> callback)
{
	if (!callback) { return false; }

	beginOverlapCallbacks.push_back(std::move(callback));
	return true;
}

bool ColliderComponent::BindEndOverlap(std::function<void(const OverlapInfo&)> callback)
{
	if (!callback) { return false; }

	endOverlapCallbacks.push_back(std::move(callback));
	return true;
}

void ColliderComponent::NotifyBeginOverlap(const OverlapInfo& info) const
{
	for (const std::function<void(const OverlapInfo&)>& callback : beginOverlapCallbacks)
	{
		callback(info);
	}
}

void ColliderComponent::NotifyEndOverlap(const OverlapInfo& info) const
{
	for (const std::function<void(const OverlapInfo&)>& callback : endOverlapCallbacks)
	{
		callback(info);
	}
}

bool ColliderComponent::BindHit(std::function<void(const HitInfo&)> callback)
{
	if (!callback) { return false; }

	hitCallbacks.push_back(std::move(callback));
	return true;
}

void ColliderComponent::NotifyHit(const HitInfo& info) const
{
	for (const std::function<void(const HitInfo&)>& callback : hitCallbacks)
	{
		callback(info);
	}
}
