#pragma once

#include "Core/Math/Quaternion.h"
#include "Core/Math/Vector3.h"
#include "CollisionChannel.h"
#include "OverlapResult.h"
#include "RaycastHit.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

class ColliderComponent;
struct JoltPhysicsSceneState;

/** 물리 씬에 등록한 바디가 어떻게 동작하는지다. */
enum class PhysicsBodyKind : unsigned char
{
	// 움직이지 않고 다른 바디를 막는다.
	Static,
	// 물리 시뮬레이션으로 움직이고 다른 바디를 막는다.
	Dynamic,
	// 막지 않고 겹침만 감지한다. 멈춰서 잠든 바디도 계속 감지한다.
	Sensor,
	// 코드가 MoveBody로 옮기고 응답이 Block인 바디에만 막히며 동적 바디를 민다. 겹침은 같은 모양의 내부 바디로 알린다.
	// Hit은 MoveBody에서 부딪힌 접촉과 내부 바디에 닿은 동적 바디로 기록해 다음 Update 끝에 보낸다.
	// Jolt 키네마틱 바디가 아니라 CharacterVirtual로 구현한다.
	Kinematic
};

/** 등록한 바디의 ID다. 발급한 물리 씬에서만 사용한다. */
struct PhysicsBodyID
{
	std::uint64_t value = 0;

	bool operator==(const PhysicsBodyID& other) const = default;
};

/** 박스 모양이다. 중심에서 각 축의 면까지의 거리(cm)이며 각 축이 유한한 양수여야 한다. */
struct PhysicsBoxShape
{
	Vector3 halfExtentsCm;
};

/** Y축으로 선 캡슐 모양이다. halfHeightCm은 중심에서 끝까지(반구 포함)의 거리(cm)이며, radiusCm 이하이면 구로 만든다. */
struct PhysicsCapsuleShape
{
	float radiusCm = 0.0f;
	float halfHeightCm = 0.0f;
};

/** 바디 원점 기준의 모양이다. 길이 단위는 cm이고 배율을 이미 적용한 값이다. */
struct PhysicsShapeSettings
{
	// 바디 원점에서 모양 중심까지의 거리다. 회전 전 바디 축 기준이다.
	Vector3 centerCm;
	std::variant<PhysicsBoxShape, PhysicsCapsuleShape> shape;
};

/** 바디 원점의 월드 배치와 그 원점 기준 모양이다. 길이 단위는 cm다. */
struct PhysicsBodySettings
{
	// 바디 원점의 월드 위치와 회전이다. 객체 원점과 같다.
	Vector3 positionCm;
	Quaternion rotation;
	PhysicsShapeSettings shape;
};

/** 바디의 월드 위치(cm)와 회전이다. */
struct PhysicsBodyPose
{
	Vector3 positionCm;
	Quaternion rotation;
};

/** Kinematic 바디를 한 번 옮길 때의 설정이다. 모두 유한하고 0 이상이어야 한다. */
struct PhysicsMoveSettings
{
	// 걸어 오를 수 있는 최대 경사(도)다. 90 이하여야 한다.
	float maxSlopeAngleDegrees = 0.0f;
	// 걸어 오를 수 있는 턱 높이(cm)다. 0이면 턱을 오르지 않는다.
	float maxStepHeightCm = 0.0f;
	// 내리막이나 턱에서 바닥으로 끌어내리는 최대 거리(cm)다. 0이면 끌어내리지 않는다.
	float stickToFloorDistanceCm = 0.0f;
};

/** Kinematic 바디를 옮긴 결과다. */
struct PhysicsMoveResult
{
	Vector3 positionCm;
	// 걸을 수 있는 경사의 바닥에 서 있으면 true다.
	bool onGround = false;
};

/** JoltRuntime 초기화 뒤 생성하고 런타임 종료 전에 소멸해야 한다. */
class JoltPhysicsScene final
{
public:
	/** 레이어 매핑과 필터를 연결해 바디가 없는 물리 월드를 만든다. */
	JoltPhysicsScene();
	~JoltPhysicsScene();

	JoltPhysicsScene(const JoltPhysicsScene&) = delete;
	JoltPhysicsScene& operator=(const JoltPhysicsScene&) = delete;
	JoltPhysicsScene(JoltPhysicsScene&&) = delete;
	JoltPhysicsScene& operator=(JoltPhysicsScene&&) = delete;

	/** 부착된 콜라이더 컴포넌트의 주소를 보관한다. nullptr와 중복 등록은 무시한다. */
	void AddColliderComponent(ColliderComponent* component);

	/** 소멸하는 콜라이더 컴포넌트의 주소를 목록에서 제거한다. */
	void RemoveColliderComponent(ColliderComponent* component);

	/**
	 * 등록된 각 콜라이더의 정적 바디를 현재 배치와 모양에 맞춘다. 판단 기준은 ColliderComponent::SyncStaticBody를 따른다.
	 * 이번 호출에서 새로 시도한 등록이 하나라도 실패하면 false를 반환하되 나머지는 계속 처리한다.
	 */
	[[nodiscard]] bool PrepareStaticBodies();

	/**
	 * 월드에 등록된 삭제 예정이 아닌 객체 중 시뮬레이션이 켜진 RigidBodyComponent가 있는 콜라이더의 동적 바디를 생성한다.
	 * 판단 기준은 ColliderComponent::SyncDynamicBody를 따른다. 처리 대상 중 하나라도 생성에 실패하면 false를 반환하되 나머지는 계속 처리한다.
	 */
	[[nodiscard]] bool PrepareDynamicBodies();

	/**
	 * 정적 바디를 현재 배치에 맞추고 새 동적 바디를 준비한 뒤 프레임 경과 시간(deltaTime, 초)을 누적해 1/60초 단위로 물리를 갱신한다.
	 * 스텝이 끝나면 동적 바디의 최종 위치와 회전을 바디를 등록한 콜라이더의 객체에 반영한다.
	 * 그 뒤 스텝 중 시작되거나 끝난 겹침을 일어난 순서대로 양쪽 콜라이더에 알린다.
	 * 남은 시간은 다음 호출에 사용한다. 입력, 바디 준비 또는 물리 스텝에 오류가 있으면 false다.
	 */
	[[nodiscard]] bool Update(float deltaTime);

	/**
	 * 바디를 하나 등록한다. Dynamic의 질량 중심은 모양 중심이다. Kinematic은 MoveBody로만 옮긴다.
	 * collider는 이 바디를 등록하는 콜라이더이며 nullptr이 아니어야 한다. 소멸 전에 반환된 ID로 바디를 해제한다.
	 * Dynamic이면 물리 스텝 뒤에 collider로 위치와 회전을 반영한다.
	 * 성공하면 씬에서 사용할 ID를 반환한다. 입력이 유효하지 않거나 바디를 등록할 수 없으면 nullopt다.
	 */
	std::optional<PhysicsBodyID> AddBody(const PhysicsBodySettings& settings, PhysicsBodyKind kind, ColliderComponent* collider);

	/**
	 * 이 씬에서 발급한 ID로 바디를 제거하고 해제한다. 이미 제거된 ID는 무시한다.
	 * notifyEndOverlap이 true면 이 바디와 겹쳐 있던 쌍마다 양쪽 콜라이더에 겹침 끝을 알린다. 콜라이더의 소유 객체가 온전할 때만 true를 넘긴다.
	 */
	void RemoveBody(PhysicsBodyID bodyID, bool notifyEndOverlap);

	/** 현재 월드 위치와 회전을 조회한다. 이 씬에 등록된 바디가 없으면 nullopt다. */
	std::optional<PhysicsBodyPose> GetBodyPose(PhysicsBodyID bodyID) const;

	/**
	 * 바디를 주어진 월드 위치와 회전으로 바로 옮긴다. 모양은 바꾸지 않는다.
	 * 이 씬에 등록된 바디가 없거나 Kinematic 바디이거나 값이 유효하지 않으면 옮기지 않고 false다.
	 */
	bool SetBodyPose(PhysicsBodyID bodyID, const PhysicsBodyPose& pose);

	/**
	 * Kinematic 바디를 start에 놓고 velocity(cm/s)로 deltaTime(초)만큼 옮긴다. 벽과 바닥에 막혀 미끄러지고 턱을 오른다.
	 * Kinematic으로 등록한 ID가 아니거나 입력이 유효하지 않으면 nullopt다. deltaTime이 0이면 옮기지 않는다.
	 */
	std::optional<PhysicsMoveResult> MoveBody(PhysicsBodyID bodyID, const PhysicsBodyPose& start,
		const Vector3& velocityCmPerSecond, float deltaTime, const PhysicsMoveSettings& settings);

	/**
	 * startCm에서 endCm까지 선을 그어 channel에 대한 응답이 Block인 콜라이더 중 가장 가까운 것을 찾는다.
	 * ignoredGameObject의 콜라이더는 건너뛴다. 맞은 것이 없거나 입력이 유효하지 않거나 두 점이 같으면 nullopt다.
	 * 호출 시점의 바디 위치를 본다. Transform만 옮긴 정적 콜라이더는 다음 Update에서 바디에 반영된다.
	 */
	std::optional<RaycastHit> Raycast(const Vector3& startCm, const Vector3& endCm, CollisionChannel channel, const GameObject* ignoredGameObject = nullptr) const;

	/**
	 * start의 배치에 놓은 모양을 회전은 그대로 둔 채 원점이 endCm에 올 때까지 밀어, channel에 대한 응답이 Block인 콜라이더 중 가장 먼저 닿는 것을 찾는다.
	 * ignoredGameObject의 콜라이더는 건너뛴다. 닿은 것이 없거나 입력이 유효하지 않거나 두 위치가 같으면 nullopt다.
	 * 처음부터 겹친 콜라이더는 더 파고드는 방향으로 밀 때만 거리 0으로 맞는다.
	 * 호출 시점의 바디 위치를 본다. Transform만 옮긴 정적 콜라이더는 다음 Update에서 바디에 반영된다.
	 */
	std::optional<RaycastHit> SweepShape(const PhysicsBodySettings& start, const Vector3& endCm, CollisionChannel channel, const GameObject* ignoredGameObject = nullptr) const;

	/**
	 * settings의 배치와 모양에 겹친 콜라이더 중 channel에 대한 응답이 Overlap이나 Block인 것의 소유 객체를 모은다. 객체마다 하나다.
	 * ignoredGameObject의 콜라이더는 건너뛴다. 겹친 것이 없거나 입력이 유효하지 않으면 빈 목록이다.
	 * 호출 시점의 바디 위치를 본다. Transform만 옮긴 정적 콜라이더는 다음 Update에서 바디에 반영된다.
	 */
	std::vector<OverlapResult> OverlapShape(const PhysicsBodySettings& settings, CollisionChannel channel, const GameObject* ignoredGameObject = nullptr) const;

	/** 지금 등록된 바디 수다. 정적, 동적, 키네마틱 바디를 모두 센다. */
	std::uint32_t GetBodyCount() const;

	/** 등록할 수 있는 바디 수의 상한이다. 이 수에 이르면 AddBody가 실패한다. */
	std::uint32_t GetMaxBodyCount() const;

	/** 바디에 적용하는 중력 가속도(cm/s^2)다. */
	Vector3 GetGravity() const;

private:
	std::unique_ptr<JoltPhysicsSceneState> state;
};
