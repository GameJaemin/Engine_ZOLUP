#include "JoltPhysicsScene.h"

#include "Component/ColliderComponent.h"
#include "Component/RigidBodyComponent.h"
#include "GameObject.h"
#include "JoltBroadPhaseLayers.h"
#include "JoltObjectLayers.h"
#include "World.h"

#include <Jolt/Core/JobSystemSingleThreaded.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyFilter.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/ContactListener.h>
#include <Jolt/Physics/Collision/NarrowPhaseQuery.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/SubShapeIDPair.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/EPhysicsUpdateError.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <variant>
#include <vector>

namespace
{
	constexpr float MetersToCm = 100.0f;

	bool IsFinite(const Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	/** 모양 입력이 유효하면 m 단위의 Jolt 모양을 만든다. 아니면 nullptr다. */
	JPH::RefConst<JPH::Shape> MakeJoltShape(const PhysicsBoxShape& box)
	{
		constexpr float CmToMeters = 0.01f;
		const Vector3 halfExtents = box.halfExtentsCm * CmToMeters;
		if (!IsFinite(halfExtents)) { return nullptr; }
		if (halfExtents.x <= 0.0f || halfExtents.y <= 0.0f || halfExtents.z <= 0.0f) { return nullptr; }

		return new JPH::BoxShape(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z));
	}

	/** 모양 입력이 유효하면 m 단위의 Jolt 캡슐을 만든다. 원통 부분이 없으면 구다. 입력이 유효하지 않으면 nullptr다. */
	JPH::RefConst<JPH::Shape> MakeJoltShape(const PhysicsCapsuleShape& capsule)
	{
		constexpr float CmToMeters = 0.01f;
		const float radius = capsule.radiusCm * CmToMeters;
		const float halfHeight = capsule.halfHeightCm * CmToMeters;
		if (!std::isfinite(radius) || !std::isfinite(halfHeight) || radius <= 0.0f) { return nullptr; }

		// Jolt 캡슐은 원통 부분의 절반 높이를 받고 0을 허용하지 않는다.
		const float cylinderHalfHeight = halfHeight - radius;
		if (cylinderHalfHeight <= 0.0f) { return new JPH::SphereShape(radius); }
		return new JPH::CapsuleShape(cylinderHalfHeight, radius);
	}

	/** 입력이 유효하면 바디 원점에서 중심 오프셋만큼 옮긴 m 단위의 Jolt 모양을 만든다. 아니면 nullptr다. */
	JPH::RefConst<JPH::Shape> MakeLocalShape(const PhysicsShapeSettings& settings)
	{
		constexpr float CmToMeters = 0.01f;
		const Vector3 shapeCenter = settings.centerCm * CmToMeters;
		if (!IsFinite(shapeCenter)) { return nullptr; }

		const JPH::RefConst<JPH::Shape> localShape = std::visit([](const auto& shape) { return MakeJoltShape(shape); }, settings.shape);
		if (localShape == nullptr) { return nullptr; }

		// 바디 원점은 객체 원점에 두고, 모양은 원점에서 중심 오프셋만큼 옮겨 감싼다.
		return new JPH::RotatedTranslatedShape(
			JPH::Vec3(shapeCenter.x, shapeCenter.y, shapeCenter.z), JPH::Quat::sIdentity(), localShape);
	}

	/** 길이가 유한한 양수인 회전을 단위 쿼터니언으로 바꾼다. 아니면 nullopt다. */
	std::optional<JPH::Quat> MakeUnitRotation(const Quaternion& rotation)
	{
		const JPH::Quat joltRotation(rotation.x, rotation.y, rotation.z, rotation.w);
		const float rotationLength = joltRotation.Length();
		if (!std::isfinite(rotationLength) || rotationLength <= 0.0f) { return std::nullopt; }

		// 행렬에서 분해한 회전은 길이가 1에서 조금 벗어날 수 있고, Jolt는 단위 쿼터니언을 요구한다.
		return joltRotation / rotationLength;
	}

	/** 입력이 유효하면 바디 원점에 회전과 중심 오프셋을 적용한 바디 설정을 만든다. 아니면 nullopt다. */
	std::optional<JPH::BodyCreationSettings> MakeBodyCreationSettings(
		const PhysicsBodySettings& settings, JPH::EMotionType motionType, JPH::ObjectLayer layer)
	{
		constexpr float CmToMeters = 0.01f;
		const Vector3 position = settings.positionCm * CmToMeters;
		if (!IsFinite(position)) { return std::nullopt; }

		const std::optional<JPH::Quat> rotation = MakeUnitRotation(settings.rotation);
		if (!rotation.has_value()) { return std::nullopt; }

		const JPH::RefConst<JPH::Shape> shape = MakeLocalShape(settings.shape);
		if (shape == nullptr) { return std::nullopt; }

		return JPH::BodyCreationSettings(
			shape.GetPtr(), JPH::RVec3(position.x, position.y, position.z), *rotation, motionType, layer);
	}

	PhysicsBodyPose ReadBodyPose(const JPH::BodyInterface& bodies, const JPH::BodyID& bodyID)
	{
		JPH::RVec3 position;
		JPH::Quat rotation;
		// 위치와 회전을 같은 바디 상태에서 읽어 한 결과로 반환한다.
		bodies.GetPositionAndRotation(bodyID, position, rotation);
		return PhysicsBodyPose{
			{
				static_cast<float>(position.GetX() * MetersToCm),
				static_cast<float>(position.GetY() * MetersToCm),
				static_cast<float>(position.GetZ() * MetersToCm)
			},
			{ rotation.GetX(), rotation.GetY(), rotation.GetZ(), rotation.GetW() }
		};
	}

	/** 두 콜라이더가 만났을 때의 응답이다. 서로의 응답 중 약한 쪽이며, 같은 객체의 콜라이더끼리는 Ignore다. */
	CollisionResponse GetPairResponse(const ColliderComponent& a, const ColliderComponent& b)
	{
		if (a.GetGameObject() == b.GetGameObject()) { return CollisionResponse::Ignore; }

		const CollisionResponse aToB = a.GetResponseToChannel(b.GetCollisionChannel());
		const CollisionResponse bToA = b.GetResponseToChannel(a.GetCollisionChannel());
		return std::min(aToB, bToA);
	}

	/** 두 콜라이더가 만났을 때 겹침을 알려야 하는지 반환한다. */
	bool ShouldNotifyOverlap(const ColliderComponent& a, const ColliderComponent& b)
	{
		return GetPairResponse(a, b) == CollisionResponse::Overlap;
	}
}

/** 접촉 하나가 생기거나 사라진 기록이다. body1의 ID가 body2보다 작다. */
struct ContactEvent
{
	JPH::BodyID body1;
	JPH::BodyID body2;
	bool added = false;
};

/** 막는 접촉 하나의 기록이다. body1의 ID가 body2보다 작고 normal은 body1에서 body2를 향한다. */
struct HitEvent
{
	JPH::BodyID body1;
	JPH::BodyID body2;
	// 접촉점들의 평균 위치다. 월드 좌표, cm 단위다.
	Vector3 contactPointCm;
	Vector3 normal;
	// 두 바디가 법선 방향으로 서로 다가오는 속도다. cm/s 단위이고, 멀어지는 중이면 음수다.
	float approachSpeedCmPerSecond = 0.0f;
};

namespace
{
	/** 한 갱신 안의 같은 쌍은 다가오는 속도가 큰 기록 하나만 남긴다. 스텝 여러 번과 Kinematic 바디의 두 기록 경로가 같은 쌍을 다시 보낼 수 있다. */
	void AddHitEvent(std::vector<HitEvent>& hits, const HitEvent& hit)
	{
		const auto existing = std::ranges::find_if(hits, [&hit](const HitEvent& recorded)
		{
			return recorded.body1 == hit.body1 && recorded.body2 == hit.body2;
		});
		if (existing == hits.end()) { hits.push_back(hit); }
		else if (existing->approachSpeedCmPerSecond < hit.approachSpeedCmPerSecond) { *existing = hit; }
	}
}

struct BodyRegistration
{
	PhysicsBodyID bodyID;
	JPH::BodyID joltBodyID;
	PhysicsBodyKind kind;
	// 비소유. 이 바디를 등록한 콜라이더다. 콜라이더는 소멸 전에 바디를 해제하므로 바디가 있는 동안 유효하다.
	ColliderComponent* collider = nullptr;
};

struct KinematicRegistration
{
	PhysicsBodyID bodyID;
	// Kinematic 바디의 구현이다. PhysicsSystem의 주소를 갖는다.
	JPH::Ref<JPH::CharacterVirtual> virtualBody;
	// 비소유. BodyRegistration::collider와 같은 수명 계약이다.
	ColliderComponent* collider = nullptr;
};

/** Kinematic 바디가 옮겨지는 중에 만난 바디를 두 콜라이더의 응답으로 걸러 Block 쌍에만 막히게 한다. 이동은 호출 스레드에서만 일어난다. */
class KinematicContactListener final : public JPH::CharacterContactListener
{
public:
	bool OnContactValidate(const JPH::CharacterVirtual* character, const JPH::BodyID& bodyID2, const JPH::SubShapeID&) override
	{
		// 콜라이더를 찾지 못하면 Jolt 기본 동작인 Block이다.
		const ColliderComponent* collider1 = FindKinematicCollider(character);
		const ColliderComponent* collider2 = FindCollider(bodyID2);
		if (collider1 == nullptr || collider2 == nullptr) { return true; }
		return GetPairResponse(*collider1, *collider2) == CollisionResponse::Block;
	}

	void OnContactAdded(const JPH::CharacterVirtual* character, const JPH::BodyID& bodyID2, const JPH::SubShapeID&,
		JPH::RVec3Arg position, JPH::Vec3Arg normal, JPH::CharacterContactSettings&) override
	{
		RecordHit(character, bodyID2, position, normal);
	}

	void OnContactPersisted(const JPH::CharacterVirtual* character, const JPH::BodyID& bodyID2, const JPH::SubShapeID&,
		JPH::RVec3Arg position, JPH::Vec3Arg normal, JPH::CharacterContactSettings&) override
	{
		RecordHit(character, bodyID2, position, normal);
	}

	// 비소유. 씬 상태의 등록 목록, Hit 기록 목록과 잠그지 않는 바디 인터페이스이며 씬 상태가 생성할 때 채운다.
	const std::vector<BodyRegistration>* bodies = nullptr;
	const std::vector<KinematicRegistration>* kinematicBodies = nullptr;
	std::vector<HitEvent>* hits = nullptr;
	// 이동은 물리 스텝 밖의 호출 스레드에서 일어나고 콜백 시점에 Jolt가 바디를 잠그고 있지 않아 잠금 없이 읽는다.
	const JPH::BodyInterface* bodyInterface = nullptr;

private:
	/**
	 * 이동 중 부딪힌 Block 접촉을 Hit으로 기록한다. 어느 쪽이든 Hit 함수가 있을 때만 기록한다.
	 * normal은 Kinematic 바디에서 상대를 향한다. 키는 내부 바디 ID를 써서 내부 바디 접촉의 기록과 합쳐진다.
	 */
	void RecordHit(const JPH::CharacterVirtual* character, const JPH::BodyID& bodyID2, JPH::RVec3Arg position, JPH::Vec3Arg normal)
	{
		if (hits == nullptr || bodyInterface == nullptr) { return; }
		const ColliderComponent* collider1 = FindKinematicCollider(character);
		const ColliderComponent* collider2 = FindCollider(bodyID2);
		if (collider1 == nullptr || collider2 == nullptr) { return; }
		if (!collider1->HasHitCallbacks() && !collider2->HasHitCallbacks()) { return; }

		// 상대가 Kinematic 바디 쪽으로 오면 상대 속도와 법선의 내적이 음수다. Kinematic 바디의 속도는 MoveBody에 넘긴 속도다.
		const JPH::Vec3 relativeVelocity = bodyInterface->GetPointVelocity(bodyID2, position) - character->GetLinearVelocity();
		const float approachSpeed = -relativeVelocity.Dot(normal) * MetersToCm;
		const Vector3 contactPointCm{
			static_cast<float>(position.GetX() * MetersToCm),
			static_cast<float>(position.GetY() * MetersToCm),
			static_cast<float>(position.GetZ() * MetersToCm)
		};

		// 일반 접촉 기록과 같이 body1이 작은 ID이고 법선은 body1에서 body2를 향한다.
		const JPH::BodyID innerBodyID = character->GetInnerBodyID();
		const bool innerFirst = innerBodyID < bodyID2;
		const JPH::Vec3 recordNormal = innerFirst ? JPH::Vec3(normal) : -normal;
		AddHitEvent(*hits, HitEvent{
			innerFirst ? innerBodyID : bodyID2,
			innerFirst ? bodyID2 : innerBodyID,
			contactPointCm,
			{ recordNormal.GetX(), recordNormal.GetY(), recordNormal.GetZ() },
			approachSpeed
		});
	}

	const ColliderComponent* FindKinematicCollider(const JPH::CharacterVirtual* character) const
	{
		if (kinematicBodies == nullptr) { return nullptr; }
		const auto registration = std::ranges::find_if(*kinematicBodies, [character](const KinematicRegistration& kinematic)
		{
			return kinematic.virtualBody.GetPtr() == character;
		});
		return registration != kinematicBodies->end() ? registration->collider : nullptr;
	}

	const ColliderComponent* FindCollider(const JPH::BodyID& joltBodyID) const
	{
		if (bodies == nullptr) { return nullptr; }
		const auto registration = std::ranges::find(*bodies, joltBodyID, &BodyRegistration::joltBodyID);
		return registration != bodies->end() ? registration->collider : nullptr;
	}
};

/**
 * 물리 스텝 중 두 콜라이더의 응답으로 접촉을 거르거나 밀지 않는 접촉으로 바꾸고, 겹침의 시작과 끝 및 막는 접촉을 기록만 한다.
 * 스텝 중에는 바디가 잠겨 있어 게임 코드를 부를 수 없다.
 */
class OverlapContactListener final : public JPH::ContactListener
{
public:
	JPH::ValidateResult OnContactValidate(const JPH::Body& body1, const JPH::Body& body2, JPH::RVec3Arg, const JPH::CollideShapeResult&) override
	{
		// Ignore 쌍은 이 쌍의 접촉을 모두 버린다.
		return GetResponse(body1, body2) == CollisionResponse::Ignore
			? JPH::ValidateResult::RejectAllContactsForThisBodyPair
			: JPH::ValidateResult::AcceptAllContactsForThisBodyPair;
	}

	void OnContactAdded(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override
	{
		MarkOverlapContact(body1, body2, settings);
		// 밀지 않는 접촉만 겹침으로 기록한다. 센서 바디끼리는 Jolt가 이미 켜 둔다.
		if (settings.mIsSensor)
		{
			events.push_back(ContactEvent{ body1.GetID(), body2.GetID(), true });
			return;
		}
		RecordHit(body1, body2, manifold);
	}

	void OnContactPersisted(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold, JPH::ContactSettings& settings) override
	{
		// 설정이 스텝마다 다시 정해지는지 확인하지 못해, 이어지는 접촉에도 같은 표시를 한다.
		MarkOverlapContact(body1, body2, settings);
		if (!settings.mIsSensor) { RecordHit(body1, body2, manifold); }
	}

	void OnContactRemoved(const JPH::SubShapeIDPair& pair) override
	{
		// 이 시점에는 바디를 읽을 수 없다. 겹침으로 기록된 쌍인지는 스텝 뒤에 가린다.
		events.push_back(ContactEvent{ pair.GetBody1ID(), pair.GetBody2ID(), false });
	}

	// 작업 실행기가 호출 스레드 하나만 쓰므로 잠금 없이 추가한다.
	std::vector<ContactEvent> events;
	// 물리 갱신 동안 쌓은 막는 접촉이다. 같은 쌍은 하나만 두며 DispatchHits가 비운다.
	std::vector<HitEvent> hits;
	// 비소유. 씬 상태의 바디 등록 목록이며 씬 상태가 생성할 때 채운다. 스텝 중에는 바뀌지 않는다.
	const std::vector<BodyRegistration>* bodies = nullptr;

private:
	/** 어느 쪽이든 Hit 함수가 있으면 막는 접촉을 기록한다. 한 갱신 안의 같은 쌍은 다가오는 속도가 큰 기록 하나만 남긴다. */
	void RecordHit(const JPH::Body& body1, const JPH::Body& body2, const JPH::ContactManifold& manifold)
	{
		// Kinematic 바디의 내부 바디와 동적 바디의 접촉도 기록한다. 같은 쌍을 이동 중 접촉으로도 기록하면 AddHitEvent가 합친다.
		const ColliderComponent* collider1 = FindCollider(body1.GetID());
		const ColliderComponent* collider2 = FindCollider(body2.GetID());
		if (collider1 == nullptr || collider2 == nullptr) { return; }
		if (!collider1->HasHitCallbacks() && !collider2->HasHitCallbacks()) { return; }
		if (manifold.mRelativeContactPointsOn1.empty()) { return; }

		JPH::Vec3 pointSum = JPH::Vec3::sZero();
		for (const JPH::Vec3& point : manifold.mRelativeContactPointsOn1) { pointSum += point; }
		const JPH::RVec3 contactPoint = manifold.mBaseOffset + pointSum / static_cast<float>(manifold.mRelativeContactPointsOn1.size());

		// 법선이 body1에서 body2를 향하므로 body2가 body1 쪽으로 오면 상대 속도와 법선의 내적이 음수다.
		const JPH::Vec3 relativeVelocity = body2.GetPointVelocity(contactPoint) - body1.GetPointVelocity(contactPoint);
		const float approachSpeed = -relativeVelocity.Dot(manifold.mWorldSpaceNormal) * MetersToCm;
		const JPH::Vec3 normal = manifold.mWorldSpaceNormal;
		const HitEvent hit{
			body1.GetID(),
			body2.GetID(),
			{
				static_cast<float>(contactPoint.GetX() * MetersToCm),
				static_cast<float>(contactPoint.GetY() * MetersToCm),
				static_cast<float>(contactPoint.GetZ() * MetersToCm)
			},
			{ normal.GetX(), normal.GetY(), normal.GetZ() },
			approachSpeed
		};

		// 한 프레임에 스텝이 여러 번 돌면 같은 쌍이 다시 온다. 세게 부딪힌 스텝을 잃지 않도록 큰 값을 남긴다.
		AddHitEvent(hits, hit);
	}

	/** 쌍의 응답이 Overlap이면 밀지 않는 접촉으로 표시한다. */
	void MarkOverlapContact(const JPH::Body& body1, const JPH::Body& body2, JPH::ContactSettings& settings) const
	{
		if (GetResponse(body1, body2) == CollisionResponse::Overlap) { settings.mIsSensor = true; }
	}

	/** 두 바디를 등록한 콜라이더의 쌍 응답이다. 콜라이더를 찾지 못하면 Jolt 기본 동작인 Block이다. */
	CollisionResponse GetResponse(const JPH::Body& body1, const JPH::Body& body2) const
	{
		const ColliderComponent* collider1 = FindCollider(body1.GetID());
		const ColliderComponent* collider2 = FindCollider(body2.GetID());
		if (collider1 == nullptr || collider2 == nullptr) { return CollisionResponse::Block; }
		return GetPairResponse(*collider1, *collider2);
	}

	const ColliderComponent* FindCollider(const JPH::BodyID& joltBodyID) const
	{
		if (bodies == nullptr) { return nullptr; }
		const auto registration = std::ranges::find(*bodies, joltBodyID, &BodyRegistration::joltBodyID);
		return registration != bodies->end() ? registration->collider : nullptr;
	}
};

/** 지금 접촉 중인 센서 쌍이다. body1의 ID가 body2보다 작다. */
struct OverlapPair
{
	JPH::BodyID body1;
	JPH::BodyID body2;
	// 이 쌍 사이에 남아 있는 접촉 수다. 0이 되면 목록에서 지운다.
	int contactCount = 0;
	// BeginOverlap을 알린 쌍인지다. 응답 규칙으로 걸러진 쌍은 false이고 EndOverlap도 알리지 않는다.
	bool notified = false;
};

/** 스텝 뒤에 양쪽 콜라이더에 보낼 겹침 알림 하나다. */
struct OverlapNotification
{
	ColliderComponent* collider1 = nullptr;
	ColliderComponent* collider2 = nullptr;
	// true면 겹침 시작, false면 겹침 끝이다.
	bool begin = false;
};

struct JoltPhysicsSceneState
{
	JoltBroadPhaseLayerMapping broadPhaseLayerMapping;
	JoltObjectLayerPairFilter objectLayerPairFilter;
	// 검색 표는 생성 시 매핑과 충돌 쌍 규칙을 읽으므로 두 설정을 먼저 생성한다.
	JPH::ObjectVsBroadPhaseLayerFilterTable objectVsBroadPhaseLayerFilter{ broadPhaseLayerMapping, JoltBroadPhaseLayers::Count, objectLayerPairFilter, JoltObjectLayers::Count };
	// 비소유. 컴포넌트가 부착 및 소멸 시 등록과 해제를 요청한다.
	std::vector<ColliderComponent*> colliderComponents;
	std::vector<BodyRegistration> bodies;
	std::vector<OverlapPair> overlaps;
	// PhysicsSystem이 주소를 참조하므로 그보다 먼저 선언해 나중에 소멸시킨다.
	OverlapContactListener contactListener;
	// 각 CharacterVirtual이 주소를 참조하므로 kinematicBodies보다 먼저 선언해 나중에 소멸시킨다.
	KinematicContactListener kinematicContactListener;
	// Jolt 바디 슬롯이 재사용되어도 제거된 씬 ID는 다시 발급하지 않는다.
	std::uint64_t nextBodyID = 1;
	double accumulatedTime = 0.0;
	// 물리 스텝에서 사용할 임시 메모리 할당기와 호출 스레드의 작업 실행기를 씬이 소유한다.
	JPH::TempAllocatorMalloc tempAllocator;
	JPH::JobSystemSingleThreaded jobSystem{ JPH::cMaxPhysicsJobs };
	// PhysicsSystem이 매핑과 필터를 참조하므로 그것들보다 먼저 소멸하도록 뒤에 둔다.
	JPH::PhysicsSystem physicsSystem;
	// CharacterVirtual이 PhysicsSystem을 참조하므로 그보다 먼저 소멸하도록 마지막에 둔다.
	std::vector<KinematicRegistration> kinematicBodies;

	JoltPhysicsSceneState()
	{
		constexpr JPH::uint MaxBodies = 64;
		constexpr JPH::uint AutoBodyMutexCount = 0;
		constexpr JPH::uint MaxBodyPairs = 256;
		constexpr JPH::uint MaxContactConstraints = 64;
		// Jolt 바디 생성 이후 등록 목록에 추가할 때 재할당하지 않도록 공간을 확보한다.
		bodies.reserve(MaxBodies);
		physicsSystem.Init(MaxBodies, AutoBodyMutexCount, MaxBodyPairs, MaxContactConstraints, broadPhaseLayerMapping, objectVsBroadPhaseLayerFilter, objectLayerPairFilter);
		contactListener.bodies = &bodies;
		physicsSystem.SetContactListener(&contactListener);
		kinematicContactListener.bodies = &bodies;
		kinematicContactListener.kinematicBodies = &kinematicBodies;
		kinematicContactListener.hits = &contactListener.hits;
		kinematicContactListener.bodyInterface = &physicsSystem.GetBodyInterfaceNoLock();
	}
};

namespace
{
	/** Jolt 바디 ID로 그 바디를 등록한 콜라이더를 찾는다. 이미 제거된 바디면 nullptr다. */
	ColliderComponent* FindCollider(const JoltPhysicsSceneState& state, const JPH::BodyID& joltBodyID)
	{
		const auto registration = std::ranges::find(state.bodies, joltBodyID, &BodyRegistration::joltBodyID);
		return registration != state.bodies.end() ? registration->collider : nullptr;
	}

	/** 질의가 만난 바디를 콜라이더의 응답으로 걸러 channel에 대한 응답이 minResponse 이상인 것만 맞게 한다. */
	class QueryBodyFilter final : public JPH::BodyFilter
	{
	public:
		QueryBodyFilter(const JoltPhysicsSceneState& sceneState, CollisionChannel queryChannel, CollisionResponse minimumResponse, const GameObject* ignored)
			: state(sceneState), channel(queryChannel), minResponse(minimumResponse), ignoredGameObject(ignored)
		{
		}

		bool ShouldCollide(const JPH::BodyID& joltBodyID) const override
		{
			const ColliderComponent* collider = FindCollider(state, joltBodyID);
			if (collider == nullptr) { return false; }
			// nullptr이면 무시할 객체가 없다는 뜻이고, 콜라이더의 소유 객체는 nullptr이 아니므로 걸리지 않는다.
			if (collider->GetGameObject() == ignoredGameObject) { return false; }
			return collider->GetResponseToChannel(channel) >= minResponse;
		}

	private:
		const JoltPhysicsSceneState& state;
		CollisionChannel channel;
		CollisionResponse minResponse;
		// 비소유. 질의 호출 동안만 쓴다.
		const GameObject* ignoredGameObject = nullptr;
	};

	/** 스텝 중 기록한 접촉을 일어난 순서대로 읽어 겹침의 시작과 끝을 양쪽 콜라이더에 알린다. */
	void DispatchOverlaps(JoltPhysicsSceneState& state)
	{
		// 알림 함수가 바디를 바꿀 수 있으므로 보낼 것을 먼저 모두 정한 뒤 부른다.
		std::vector<OverlapNotification> notifications;
		for (const ContactEvent& event : state.contactListener.events)
		{
			auto pair = std::ranges::find_if(state.overlaps, [&event](const OverlapPair& overlap)
			{
				return overlap.body1 == event.body1 && overlap.body2 == event.body2;
			});

			if (event.added)
			{
				if (pair == state.overlaps.end())
				{
					state.overlaps.push_back(OverlapPair{ event.body1, event.body2 });
					pair = std::prev(state.overlaps.end());
				}
				// 한 쌍 사이에 접촉이 여럿일 수 있어 첫 접촉에서만 시작을 알린다.
				if (++pair->contactCount != 1) { continue; }

				ColliderComponent* collider1 = FindCollider(state, event.body1);
				ColliderComponent* collider2 = FindCollider(state, event.body2);
				if (collider1 == nullptr || collider2 == nullptr || !ShouldNotifyOverlap(*collider1, *collider2)) { continue; }

				pair->notified = true;
				notifications.push_back(OverlapNotification{ collider1, collider2, true });
				continue;
			}

			// 서로 막는 접촉처럼 겹침으로 기록하지 않은 쌍은 넘어간다.
			if (pair == state.overlaps.end() || --pair->contactCount > 0) { continue; }

			const bool notified = pair->notified;
			*pair = state.overlaps.back();
			state.overlaps.pop_back();
			if (!notified) { continue; }

			// 바디가 이미 제거된 쌍은 콜라이더를 찾을 수 없어 여기서 알리지 않는다.
			ColliderComponent* collider1 = FindCollider(state, event.body1);
			ColliderComponent* collider2 = FindCollider(state, event.body2);
			if (collider1 == nullptr || collider2 == nullptr) { continue; }

			notifications.push_back(OverlapNotification{ collider1, collider2, false });
		}
		state.contactListener.events.clear();

		for (const OverlapNotification& notification : notifications)
		{
			GameObject* owner1 = notification.collider1->GetGameObject();
			GameObject* owner2 = notification.collider2->GetGameObject();
			if (owner1 == nullptr || owner2 == nullptr) { continue; }

			if (notification.begin)
			{
				notification.collider1->NotifyBeginOverlap(OverlapInfo{ *owner2 });
				notification.collider2->NotifyBeginOverlap(OverlapInfo{ *owner1 });
			}
			else
			{
				notification.collider1->NotifyEndOverlap(OverlapInfo{ *owner2 });
				notification.collider2->NotifyEndOverlap(OverlapInfo{ *owner1 });
			}
		}
	}

	/** 받는 쪽과 상대 콜라이더를 부르기 직전에 다시 찾아, 앞선 알림 함수가 바디를 지웠으면 건너뛴다. */
	void NotifyHitSide(const JoltPhysicsSceneState& state, const JPH::BodyID& receiverBody, const JPH::BodyID& otherBody,
		const Vector3& contactPointCm, const Vector3& normal, float approachSpeedCmPerSecond)
	{
		ColliderComponent* receiver = FindCollider(state, receiverBody);
		ColliderComponent* other = FindCollider(state, otherBody);
		if (receiver == nullptr || other == nullptr) { return; }

		GameObject* otherOwner = other->GetGameObject();
		if (otherOwner == nullptr) { return; }

		receiver->NotifyHit(HitInfo{ *otherOwner, contactPointCm, normal, approachSpeedCmPerSecond });
	}

	/** 물리 갱신 중 기록한 막는 접촉을 양쪽 콜라이더에 알린다. */
	void DispatchHits(JoltPhysicsSceneState& state)
	{
		// 알림 함수가 바디를 바꿔도 순회 중인 목록이 흔들리지 않도록 먼저 옮긴다.
		const std::vector<HitEvent> hits = std::move(state.contactListener.hits);
		state.contactListener.hits.clear();
		for (const HitEvent& hit : hits)
		{
			// 기록의 법선은 body1에서 body2를 향하므로 body1에는 뒤집어 넘긴다.
			NotifyHitSide(state, hit.body1, hit.body2, hit.contactPointCm, hit.normal * -1.0f, hit.approachSpeedCmPerSecond);
			NotifyHitSide(state, hit.body2, hit.body1, hit.contactPointCm, hit.normal, hit.approachSpeedCmPerSecond);
		}
	}
}

JoltPhysicsScene::JoltPhysicsScene()
	: state(std::make_unique<JoltPhysicsSceneState>())
{
}

JoltPhysicsScene::~JoltPhysicsScene()
{
	while (!state->bodies.empty())
	{
		// 월드가 통째로 사라지는 중이므로 겹침 끝을 알리지 않는다.
		RemoveBody(state->bodies.front().bodyID, false);
	}
}

void JoltPhysicsScene::AddColliderComponent(ColliderComponent* component)
{
	if (component == nullptr) { return; }

	std::vector<ColliderComponent*>& components = state->colliderComponents;
	if (std::ranges::find(components, component) != components.end()) { return; }

	components.push_back(component);
}

void JoltPhysicsScene::RemoveColliderComponent(ColliderComponent* component)
{
	std::erase(state->colliderComponents, component);
}

bool JoltPhysicsScene::PrepareStaticBodies()
{
	bool allBodiesReady = true;
	// 바디를 지울 때 겹침 종료 콜백이 불리고, 그 콜백이 콜라이더를 붙이면 목록이 늘어난다.
	// 반복자가 무효가 되지 않게 번호로 돌고, 늘어난 콜라이더는 이번 순회에서 함께 처리한다.
	for (std::size_t index = 0; index < state->colliderComponents.size(); ++index)
	{
		ColliderComponent* collider = state->colliderComponents[index];
		// 등록 대상 판단과 변경 감지는 콜라이더가 맡는다.
		if (!collider->SyncStaticBody())
		{
			allBodiesReady = false;
		}
	}
	return allBodiesReady;
}

bool JoltPhysicsScene::PrepareDynamicBodies()
{
	bool allBodiesReady = true;
	// 정적 바디를 지울 때도 겹침 종료 콜백이 불리므로 PrepareStaticBodies와 같이 번호로 돈다.
	for (std::size_t index = 0; index < state->colliderComponents.size(); ++index)
	{
		ColliderComponent* collider = state->colliderComponents[index];
		GameObject* owner = collider->GetGameObject();
		// 꺼진 객체의 바디는 SyncStaticBody가 지웠으므로 다시 만들지 않는다.
		if (owner == nullptr || owner->IsPendingDestroy() || !owner->GetWorld().ContainsGameObject(owner) || !collider->IsOwnerActive()) { continue; }

		const RigidBodyComponent* rigidBody = owner->GetComponent<RigidBodyComponent>();
		if (rigidBody == nullptr || !rigidBody->IsSimulatingPhysics()) { continue; }

		if (!collider->SyncDynamicBody())
		{
			allBodiesReady = false;
		}
	}
	return allBodiesReady;
}

bool JoltPhysicsScene::Update(float deltaTime)
{
	if (!std::isfinite(deltaTime) || deltaTime < 0.0f) { return false; }

	// 물리 스텝이 없는 프레임에도 새로 배치된 콜라이더를 등록한다. 앞쪽이 실패해도 동적 바디 준비를 진행한다.
	const bool staticPrepared = PrepareStaticBodies();
	const bool dynamicPrepared = PrepareDynamicBodies();
	const bool prepared = staticPrepared && dynamicPrepared;

	constexpr float FixedDeltaTime = 1.0f / 60.0f;
	state->accumulatedTime += deltaTime;
	if (state->accumulatedTime < FixedDeltaTime)
	{
		// Kinematic 바디의 Hit은 스텝이 아니라 MoveBody에서 기록되므로 스텝이 없는 프레임에도 보낸다.
		DispatchHits(*state);
		return prepared;
	}

	do
	{
		const JPH::EPhysicsUpdateError result = state->physicsSystem.Update(
			FixedDeltaTime, 1, &state->tempAllocator, &state->jobSystem);
		// Jolt가 진행한 시간은 오류가 보고된 경우에도 다시 계산하지 않는다.
		state->accumulatedTime -= FixedDeltaTime;
		if (result != JPH::EPhysicsUpdateError::None) { return false; }
	} while (state->accumulatedTime >= FixedDeltaTime);

	// 스텝이 여러 번 진행된 프레임에는 마지막 바디 상태만 반영한다.
	const JPH::BodyInterface& bodyInterface = state->physicsSystem.GetBodyInterface();
	for (const BodyRegistration& registration : state->bodies)
	{
		if (registration.kind != PhysicsBodyKind::Dynamic) { continue; }
		registration.collider->ApplyPhysicsPose(ReadBodyPose(bodyInterface, registration.joltBodyID));
	}
	DispatchOverlaps(*state);
	DispatchHits(*state);
	return prepared;
}

std::optional<PhysicsBodyID> JoltPhysicsScene::AddBody(const PhysicsBodySettings& settings, PhysicsBodyKind kind, ColliderComponent* collider)
{
	if (collider == nullptr || state->nextBodyID == 0) { return std::nullopt; }

	if (kind == PhysicsBodyKind::Kinematic)
	{
		constexpr float CmToMeters = 0.01f;
		const Vector3 position = settings.positionCm * CmToMeters;
		const std::optional<JPH::Quat> rotation = MakeUnitRotation(settings.rotation);
		const JPH::RefConst<JPH::Shape> shape = MakeLocalShape(settings.shape);
		if (!IsFinite(position) || !rotation.has_value() || shape == nullptr) { return std::nullopt; }

		// 위쪽, 경사와 밀기 값은 CharacterVirtual 기본값을 쓴다. 위쪽 +Y는 엔진의 위쪽과 같다.
		const JPH::Ref<JPH::CharacterVirtualSettings> virtualSettings = new JPH::CharacterVirtualSettings();
		virtualSettings->mShape = shape;
		// 다른 바디의 접촉과 겹침에 보이도록 같은 모양의 내부 바디를 둔다. Jolt가 잠들지 않게 만들고 옮길 때마다 따라 옮긴다.
		virtualSettings->mInnerBodyShape = shape;
		virtualSettings->mInnerBodyLayer = JoltObjectLayers::Kinematic;
		const JPH::Ref<JPH::CharacterVirtual> virtualBody = new JPH::CharacterVirtual(
			virtualSettings, JPH::RVec3(position.x, position.y, position.z), *rotation, 0, &state->physicsSystem);
		const JPH::BodyID innerBodyID = virtualBody->GetInnerBodyID();
		if (innerBodyID.IsInvalid()) { return std::nullopt; }
		virtualBody->SetListener(&state->kinematicContactListener);

		// 내부 바디도 일반 등록 목록에 넣어 기존 접촉 리스너와 겹침 처리가 콜라이더를 찾게 한다.
		const PhysicsBodyID bodyID{ state->nextBodyID };
		state->kinematicBodies.push_back(KinematicRegistration{ bodyID, virtualBody, collider });
		state->bodies.push_back(BodyRegistration{ bodyID, innerBodyID, PhysicsBodyKind::Kinematic, collider });
		++state->nextBodyID;
		return bodyID;
	}

	JPH::EMotionType motionType = JPH::EMotionType::Static;
	JPH::ObjectLayer layer = JoltObjectLayers::Static;
	// 정적 바디는 활성화할 필요가 없고, DontActivate로 추가해도 충돌 검색에 등록된다.
	JPH::EActivation activation = JPH::EActivation::DontActivate;
	switch (kind)
	{
	case PhysicsBodyKind::Static:
		break;
	case PhysicsBodyKind::Dynamic:
		motionType = JPH::EMotionType::Dynamic;
		layer = JoltObjectLayers::Dynamic;
		// 이후 첫 물리 스텝에서 바로 시뮬레이션할 수 있게 한다.
		activation = JPH::EActivation::Activate;
		break;
	case PhysicsBodyKind::Sensor:
		motionType = JPH::EMotionType::Kinematic;
		layer = JoltObjectLayers::Sensor;
		// 깨어 있는 키네마틱 센서만 잠든 바디를 감지한다. 깨어 있는 센서는 스스로 잠들지 않는다.
		activation = JPH::EActivation::Activate;
		break;
	}

	std::optional<JPH::BodyCreationSettings> creationSettings = MakeBodyCreationSettings(settings, motionType, layer);
	if (!creationSettings.has_value()) { return std::nullopt; }
	// 센서는 접촉 콜백은 받지만 상대를 밀어내지 않는다.
	creationSettings->mIsSensor = kind == PhysicsBodyKind::Sensor;

	JPH::BodyInterface& bodyInterface = state->physicsSystem.GetBodyInterface();
	const JPH::BodyID joltBodyID = bodyInterface.CreateAndAddBody(*creationSettings, activation);
	if (joltBodyID.IsInvalid()) { return std::nullopt; }

	const PhysicsBodyID bodyID{ state->nextBodyID };
	state->bodies.push_back(BodyRegistration{ bodyID, joltBodyID, kind, collider });
	++state->nextBodyID;
	return bodyID;
}

void JoltPhysicsScene::RemoveBody(PhysicsBodyID bodyID, bool notifyEndOverlap)
{
	const auto registration = std::ranges::find(state->bodies, bodyID, &BodyRegistration::bodyID);
	if (registration == state->bodies.end()) { return; }

	const JPH::BodyID joltBodyID = registration->joltBodyID;
	ColliderComponent* collider = registration->collider;

	// 이 바디가 낀 겹침을 목록에서 지우고, 시작을 알렸던 쌍의 상대를 모은다.
	// Jolt가 다음 스텝에 보내는 접촉 제거는 목록에 쌍이 없어 넘어간다.
	std::vector<ColliderComponent*> others;
	for (std::size_t index = 0; index < state->overlaps.size();)
	{
		OverlapPair& pair = state->overlaps[index];
		if (pair.body1 != joltBodyID && pair.body2 != joltBodyID)
		{
			++index;
			continue;
		}

		if (notifyEndOverlap && pair.notified)
		{
			ColliderComponent* other = FindCollider(*state, pair.body1 == joltBodyID ? pair.body2 : pair.body1);
			if (other != nullptr) { others.push_back(other); }
		}
		pair = state->overlaps.back();
		state->overlaps.pop_back();
	}

	if (registration->kind == PhysicsBodyKind::Kinematic)
	{
		// 내부 바디는 CharacterVirtual이 소유하므로 등록을 지워 CharacterVirtual과 함께 해제한다.
		const auto kinematic = std::ranges::find(state->kinematicBodies, bodyID, &KinematicRegistration::bodyID);
		if (kinematic != state->kinematicBodies.end())
		{
			*kinematic = state->kinematicBodies.back();
			state->kinematicBodies.pop_back();
		}
	}
	else
	{
		JPH::BodyInterface& bodyInterface = state->physicsSystem.GetBodyInterface();
		// 등록된 바디는 충돌 검색에서 먼저 빼야 DestroyBody로 해제할 수 있다.
		bodyInterface.RemoveBody(joltBodyID);
		bodyInterface.DestroyBody(joltBodyID);
	}
	// 등록 순서는 사용 계약에 포함되지 않으므로 마지막 항목으로 빈 자리를 채운다.
	*registration = state->bodies.back();
	state->bodies.pop_back();

	// 바디와 목록 정리를 끝낸 뒤에 알린다. 알림 함수가 다른 바디를 바꿔도 이 함수의 처리와 겹치지 않는다.
	if (others.empty()) { return; }

	GameObject* owner = collider->GetGameObject();
	if (owner == nullptr) { return; }
	for (ColliderComponent* other : others)
	{
		GameObject* otherOwner = other->GetGameObject();
		if (otherOwner == nullptr) { continue; }

		collider->NotifyEndOverlap(OverlapInfo{ *otherOwner });
		other->NotifyEndOverlap(OverlapInfo{ *owner });
	}
}

std::optional<PhysicsBodyPose> JoltPhysicsScene::GetBodyPose(PhysicsBodyID bodyID) const
{
	const auto registration = std::ranges::find(state->bodies, bodyID, &BodyRegistration::bodyID);
	if (registration == state->bodies.end()) { return std::nullopt; }

	return ReadBodyPose(state->physicsSystem.GetBodyInterface(), registration->joltBodyID);
}

bool JoltPhysicsScene::SetBodyPose(PhysicsBodyID bodyID, const PhysicsBodyPose& pose)
{
	const auto registration = std::ranges::find(state->bodies, bodyID, &BodyRegistration::bodyID);
	if (registration == state->bodies.end()) { return false; }
	// 내부 바디만 옮기면 CharacterVirtual과 위치가 어긋난다. Kinematic 바디는 MoveBody로 옮긴다.
	if (registration->kind == PhysicsBodyKind::Kinematic) { return false; }

	constexpr float CmToMeters = 0.01f;
	const Vector3 position = pose.positionCm * CmToMeters;
	if (!IsFinite(position)) { return false; }

	const JPH::Quat rotation(pose.rotation.x, pose.rotation.y, pose.rotation.z, pose.rotation.w);
	const float rotationLength = rotation.Length();
	if (!std::isfinite(rotationLength) || rotationLength <= 0.0f) { return false; }

	// 키네마틱 센서는 깨어 있어야 잠든 바디를 감지하므로 옮길 때도 깨운다.
	state->physicsSystem.GetBodyInterface().SetPositionAndRotation(
		registration->joltBodyID, JPH::RVec3(position.x, position.y, position.z), rotation / rotationLength, JPH::EActivation::Activate);
	return true;
}

std::optional<PhysicsMoveResult> JoltPhysicsScene::MoveBody(PhysicsBodyID bodyID, const PhysicsBodyPose& start,
	const Vector3& velocityCmPerSecond, float deltaTime, const PhysicsMoveSettings& settings)
{
	const auto registration = std::ranges::find(state->kinematicBodies, bodyID, &KinematicRegistration::bodyID);
	if (registration == state->kinematicBodies.end()) { return std::nullopt; }

	constexpr float CmToMeters = 0.01f;
	const Vector3 position = start.positionCm * CmToMeters;
	const Vector3 velocity = velocityCmPerSecond * CmToMeters;
	const std::optional<JPH::Quat> rotation = MakeUnitRotation(start.rotation);
	if (!IsFinite(position) || !IsFinite(velocity) || !rotation.has_value()) { return std::nullopt; }
	if (!std::isfinite(deltaTime) || deltaTime < 0.0f) { return std::nullopt; }

	const float maxSlopeAngle = settings.maxSlopeAngleDegrees;
	const float stepHeight = settings.maxStepHeightCm * CmToMeters;
	const float stickToFloorDistance = settings.stickToFloorDistanceCm * CmToMeters;
	if (!std::isfinite(maxSlopeAngle) || maxSlopeAngle < 0.0f || maxSlopeAngle > 90.0f) { return std::nullopt; }
	if (!std::isfinite(stepHeight) || stepHeight < 0.0f || !std::isfinite(stickToFloorDistance) || stickToFloorDistance < 0.0f) { return std::nullopt; }

	// Transform을 직접 옮긴 경우도 반영하도록 매번 시작 위치와 회전을 넣는다.
	JPH::CharacterVirtual& virtualBody = *registration->virtualBody;
	virtualBody.SetPosition(JPH::RVec3(position.x, position.y, position.z));
	virtualBody.SetRotation(*rotation);
	if (deltaTime > 0.0f)
	{
		virtualBody.SetMaxSlopeAngle(JPH::DegreesToRadians(maxSlopeAngle));
		virtualBody.SetLinearVelocity(JPH::Vec3(velocity.x, velocity.y, velocity.z));

		JPH::CharacterVirtual::ExtendedUpdateSettings update;
		update.mStickToFloorStepDown = JPH::Vec3(0.0f, -stickToFloorDistance, 0.0f);
		update.mWalkStairsStepUp = JPH::Vec3(0.0f, stepHeight, 0.0f);
		// 중력은 다른 바디 위에 섰을 때 그 바디를 누르는 데만 쓰인다. 이동 속도의 중력은 호출자가 넣는다.
		virtualBody.ExtendedUpdate(deltaTime, state->physicsSystem.GetGravity(), update,
			state->physicsSystem.GetDefaultBroadPhaseLayerFilter(JoltObjectLayers::Kinematic),
			state->physicsSystem.GetDefaultLayerFilter(JoltObjectLayers::Kinematic),
			JPH::BodyFilter(), JPH::ShapeFilter(), state->tempAllocator);
	}

	const JPH::RVec3 newPosition = virtualBody.GetPosition();
	return PhysicsMoveResult{
		.positionCm = Vector3{ static_cast<float>(newPosition.GetX()), static_cast<float>(newPosition.GetY()), static_cast<float>(newPosition.GetZ()) } * MetersToCm,
		.onGround = virtualBody.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround
	};
}

std::optional<RaycastHit> JoltPhysicsScene::Raycast(const Vector3& startCm, const Vector3& endCm, CollisionChannel channel, const GameObject* ignoredGameObject) const
{
	// 범위 밖 칸은 콜라이더의 응답 배열에 없다.
	if (static_cast<std::size_t>(channel) >= MaxCollisionChannelCount) { return std::nullopt; }

	constexpr float CmToMeters = 0.01f;
	const Vector3 start = startCm * CmToMeters;
	// 시작점에서 끝점까지의 벡터다. 길이가 광선의 길이(m)다.
	const Vector3 direction = (endCm - startCm) * CmToMeters;
	if (!IsFinite(start) || !IsFinite(direction)) { return std::nullopt; }

	const float length = direction.Length();
	if (!std::isfinite(length) || length <= 0.0f) { return std::nullopt; }

	const JPH::RRayCast ray(JPH::RVec3(start.x, start.y, start.z), JPH::Vec3(direction.x, direction.y, direction.z));
	const QueryBodyFilter bodyFilter(*state, channel, CollisionResponse::Block, ignoredGameObject);
	// mFraction은 광선 전체 길이 중 맞은 지점의 비율(0에서 1)이다.
	JPH::RayCastResult result;
	if (!state->physicsSystem.GetNarrowPhaseQuery().CastRay(ray, result, {}, {}, bodyFilter)) { return std::nullopt; }

	ColliderComponent* collider = FindCollider(*state, result.mBodyID);
	if (collider == nullptr || collider->GetGameObject() == nullptr) { return std::nullopt; }

	const JPH::RVec3 point = ray.GetPointOnRay(result.mFraction);
	// 시작점이 콜라이더 안이면 맞은 위치가 표면이 아니어서 면의 법선이 없다. 광선의 반대 방향을 쓴다.
	Vector3 normal = direction / -length;
	if (result.mFraction > 0.0f)
	{
		const JPH::BodyLockRead lock(state->physicsSystem.GetBodyLockInterface(), result.mBodyID);
		if (lock.Succeeded())
		{
			const JPH::Vec3 surfaceNormal = lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, point);
			normal = Vector3{ surfaceNormal.GetX(), surfaceNormal.GetY(), surfaceNormal.GetZ() };
		}
	}

	return RaycastHit{
		.gameObject = *collider->GetGameObject(),
		.pointCm = Vector3{ static_cast<float>(point.GetX()), static_cast<float>(point.GetY()), static_cast<float>(point.GetZ()) } * MetersToCm,
		.normal = normal,
		.distanceCm = length * result.mFraction * MetersToCm
	};
}

std::optional<RaycastHit> JoltPhysicsScene::SweepShape(const PhysicsBodySettings& start, const Vector3& endCm, CollisionChannel channel, const GameObject* ignoredGameObject) const
{
	// 범위 밖 칸은 콜라이더의 응답 배열에 없다.
	if (static_cast<std::size_t>(channel) >= MaxCollisionChannelCount) { return std::nullopt; }

	constexpr float CmToMeters = 0.01f;
	const Vector3 position = start.positionCm * CmToMeters;
	// 시작 위치에서 끝 위치까지의 벡터다. 길이가 미는 거리(m)다.
	const Vector3 direction = (endCm - start.positionCm) * CmToMeters;
	const std::optional<JPH::Quat> rotation = MakeUnitRotation(start.rotation);
	const JPH::RefConst<JPH::Shape> shape = MakeLocalShape(start.shape);
	if (!IsFinite(position) || !IsFinite(direction) || !rotation.has_value() || shape == nullptr) { return std::nullopt; }

	const float length = direction.Length();
	if (!std::isfinite(length) || length <= 0.0f) { return std::nullopt; }

	// sFromWorldTransform이 원점 배치를 모양의 질량 중심 배치로 바꾼다.
	const JPH::RMat44 startTransform = JPH::RMat44::sRotationTranslation(*rotation, JPH::RVec3(position.x, position.y, position.z));
	const JPH::Vec3 joltDirection(direction.x, direction.y, direction.z);
	const JPH::RShapeCast shapeCast = JPH::RShapeCast::sFromWorldTransform(shape.GetPtr(), JPH::Vec3::sReplicate(1.0f), startTransform, joltDirection);
	const QueryBodyFilter bodyFilter(*state, channel, CollisionResponse::Block, ignoredGameObject);
	JPH::ClosestHitCollisionCollector<JPH::CastShapeCollector> collector;
	state->physicsSystem.GetNarrowPhaseQuery().CastShape(shapeCast, JPH::ShapeCastSettings(), JPH::RVec3::sZero(), collector, {}, {}, bodyFilter);
	if (!collector.HadHit()) { return std::nullopt; }

	// mFraction은 미는 거리 중 닿은 지점의 비율(0에서 1)이다. 2번이 월드 쪽 바디다.
	const JPH::ShapeCastResult& hit = collector.mHit;
	ColliderComponent* collider = FindCollider(*state, hit.mBodyID2);
	if (collider == nullptr || collider->GetGameObject() == nullptr) { return std::nullopt; }

	// mPenetrationAxis는 민 모양에서 맞은 콜라이더 쪽을 향하므로 뒤집어 맞은 면의 바깥 방향으로 쓴다. 길이가 0이면 미는 방향의 반대를 쓴다.
	const JPH::Vec3 surfaceNormal = (-hit.mPenetrationAxis).NormalizedOr(joltDirection / -length);
	return RaycastHit{
		.gameObject = *collider->GetGameObject(),
		.pointCm = Vector3{ hit.mContactPointOn2.GetX(), hit.mContactPointOn2.GetY(), hit.mContactPointOn2.GetZ() } * MetersToCm,
		.normal = Vector3{ surfaceNormal.GetX(), surfaceNormal.GetY(), surfaceNormal.GetZ() },
		.distanceCm = length * hit.mFraction * MetersToCm
	};
}

std::vector<OverlapResult> JoltPhysicsScene::OverlapShape(const PhysicsBodySettings& settings, CollisionChannel channel, const GameObject* ignoredGameObject) const
{
	// 범위 밖 칸은 콜라이더의 응답 배열에 없다.
	if (static_cast<std::size_t>(channel) >= MaxCollisionChannelCount) { return {}; }

	constexpr float CmToMeters = 0.01f;
	const Vector3 position = settings.positionCm * CmToMeters;
	const std::optional<JPH::Quat> rotation = MakeUnitRotation(settings.rotation);
	const JPH::RefConst<JPH::Shape> shape = MakeLocalShape(settings.shape);
	if (!IsFinite(position) || !rotation.has_value() || shape == nullptr) { return {}; }

	// CollideShape는 모양의 질량 중심 기준 배치를 받는다. 원점 배치에 질량 중심 오프셋을 더해 바디를 등록할 때와 같은 자리에 놓는다.
	const JPH::RMat44 centerOfMassTransform = JPH::RMat44::sRotationTranslation(*rotation, JPH::RVec3(position.x, position.y, position.z)).PreTranslated(shape->GetCenterOfMass());
	const QueryBodyFilter bodyFilter(*state, channel, CollisionResponse::Overlap, ignoredGameObject);
	JPH::AllHitCollisionCollector<JPH::CollideShapeCollector> collector;
	state->physicsSystem.GetNarrowPhaseQuery().CollideShape(shape.GetPtr(), JPH::Vec3::sReplicate(1.0f), centerOfMassTransform, JPH::CollideShapeSettings(), JPH::RVec3::sZero(), collector, {}, {}, bodyFilter);

	std::vector<OverlapResult> results;
	for (const JPH::CollideShapeResult& hit : collector.mHits)
	{
		ColliderComponent* collider = FindCollider(*state, hit.mBodyID2);
		if (collider == nullptr || collider->GetGameObject() == nullptr) { continue; }

		GameObject* gameObject = collider->GetGameObject();
		const bool blocking = collider->GetResponseToChannel(channel) == CollisionResponse::Block;
		// 콜라이더가 여럿인 객체는 하나로 합치고, 하나라도 막으면 막는 것으로 둔다.
		const auto existing = std::ranges::find(results, gameObject, &OverlapResult::gameObject);
		if (existing == results.end())
		{
			results.push_back(OverlapResult{ .gameObject = gameObject, .blocking = blocking });
		}
		else if (blocking)
		{
			existing->blocking = true;
		}
	}

	return results;
}

Vector3 JoltPhysicsScene::GetGravity() const
{
	const JPH::Vec3 gravity = state->physicsSystem.GetGravity();
	return Vector3{ gravity.GetX(), gravity.GetY(), gravity.GetZ() } * MetersToCm;
}
