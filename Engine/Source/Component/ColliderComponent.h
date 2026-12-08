#pragma once

#include "Component.h"
#include "Physics/CollisionChannel.h"
#include "Physics/CollisionProfile.h"
#include "Physics/HitInfo.h"
#include "Physics/JoltPhysicsScene.h"
#include "Physics/OverlapInfo.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct Transform;

/** 콜라이더 모양들이 함께 쓰는 채널, 응답, 프리셋, 겹침 및 Hit 알림과 바디 등록을 갖는다. 모양은 파생 클래스가 만든다. */
class ColliderComponent : public Component
{
protected:
	/** BlockAll 프리셋으로 시작한다. CollisionProfile이 있을 때 만든다. */
	ColliderComponent();

public:
	~ColliderComponent() override;

	/** 소속 World의 물리 씬에 컴포넌트 주소를 등록한다. */
	void OnRegister() override;

	/** 등록한 바디를 해제한다. 겹쳐 있던 상대가 있으면 양쪽에 겹침 끝을 알린다. */
	void EndPlay() override;

	/**
	 * 정적 바디를 객체의 현재 월드 위치, 회전, 배율과 모양에 맞춘다. 매 프레임 호출해도 된다.
	 * 월드 미등록이거나 삭제 예정이면 아무것도 하지 않고 true다. 시뮬레이션이 켜진 RigidBodyComponent가 있으면 정적 바디나 센서 바디를 해제하고 true다.
	 * 입력이 마지막 시도와 같으면 아무것도 하지 않고 true다. 바뀌었으면 다시 만들고, 새 시도가 실패하면 false다.
	 * 센서 바디는 위치와 회전만 바뀌었으면 다시 만들지 않고 옮겨, 겹쳐 있던 상대와의 겹침을 유지한다.
	 * 부모 배율이 축마다 다르고 자식이 회전해 월드 행렬이 기울어지면 모양은 근삿값이 된다.
	 * 정의된 채널에 대한 응답 중 가장 강한 값이 Block이면 정적 바디, Overlap이면 센서 바디를 만들고 Ignore면 바디를 두지 않는다.
	 * 시뮬레이션이 켜진 RigidBodyComponent가 있으면 응답과 상관없이 동적 바디가 쓰인다.
	 * 그렇지 않고 UsesKinematicBody가 true면 응답과 상관없이 Kinematic 바디를 만들고, 모양이 바뀔 때만 다시 만든다.
	 * 객체가 꺼져 있으면 위 조건보다 먼저, 종류와 상관없이 바디를 지우고 겹침 끝을 알린다.
	 */
	[[nodiscard]] bool SyncStaticBody();

	/**
	 * 시뮬레이션이 켜진 RigidBodyComponent가 있는 루트 객체의 동적 바디를 등록한다. 이미 동적 바디가 있으면 true다.
	 * 객체의 ColliderComponent는 이것 하나여야 한다. 바디 원점은 객체 원점이고 질량 중심은 모양 중심이다.
	 * 조건이 맞지 않거나 등록에 실패하면 false다.
	 */
	bool SyncDynamicBody();

	/** 바디 원점의 Transform(위치 cm)에 이 모양을 배율과 함께 적용한 바디 설정을 반환한다. */
	PhysicsBodySettings MakeBodySettings(const Transform& bodyTransform) const;

	/** 이 컴포넌트가 등록한 정적 바디나 센서 바디가 있는지 반환한다. */
	bool HasStaticBody() const
	{
		return registeredBodyID.has_value() && (registeredBodyKind == PhysicsBodyKind::Static || registeredBodyKind == PhysicsBodyKind::Sensor);
	}

	/** 이 컴포넌트가 등록한 동적 바디가 있는지 반환한다. */
	bool HasDynamicBody() const { return registeredBodyID.has_value() && registeredBodyKind == PhysicsBodyKind::Dynamic; }

	/**
	 * 등록한 바디를 종류와 상관없이 해제하고 마지막 시도 기록을 지운다. 다음 물리 갱신에서 다시 등록할 수 있다.
	 * 겹쳐 있던 상대가 있으면 양쪽에 겹침 끝을 알린다.
	 */
	void UnregisterStaticBody();

	/** JoltPhysicsScene이 스텝을 마친 뒤 동적 바디에 대해 호출한다. 소유 객체의 월드 위치와 회전을 반영하고 배율은 유지한다. */
	void ApplyPhysicsPose(const PhysicsBodyPose& pose);

	/** 이 콜라이더가 속한 채널을 반환한다. 기본값은 WorldStatic이다. */
	CollisionChannel GetCollisionChannel() const { return collisionChannel; }

	/** 채널을 바꾼다. CollisionProfile에 정의되지 않은 칸이면 거절하고 기존 값을 유지한다. 값이 바뀌면 프리셋 이름이 Custom이 된다. */
	bool SetCollisionChannel(CollisionChannel newChannel);

	/** 상대 채널에 대한 응답을 반환한다. 기본값은 채널 기본 응답이고 정의되지 않은 칸은 Ignore다. channel은 MaxCollisionChannelCount보다 작아야 한다. */
	CollisionResponse GetResponseToChannel(CollisionChannel channel) const { return collisionResponses.GetResponse(channel); }

	/**
	 * 상대 채널에 대한 응답을 바꾼다. channel이 CollisionProfile에 정의되지 않은 칸이거나 response가 정의되지 않은 값이면 거절한다.
	 * 값이 바뀌면 프리셋 이름이 Custom이 된다.
	 */
	bool SetResponseToChannel(CollisionChannel channel, CollisionResponse response);

	/**
	 * 프리셋의 채널과 응답을 적용하고 프리셋 이름을 기록한다. 없는 이름이면 false이고 기존 값을 유지한다.
	 * 이미 같은 프리셋이면 아무것도 하지 않는다.
	 */
	bool SetCollisionPreset(std::string_view name);

	/**
	 * 채널과, 채널 기본 응답과 다른 칸의 응답을 적용하고 프리셋 이름을 Custom으로 한다.
	 * channel과 customResponses의 칸은 정의된 칸이어야 한다. 같은 칸이 두 번 있으면 뒤의 값을 쓴다.
	 */
	void SetCustomCollision(CollisionChannel channel, const std::vector<ChannelResponse>& customResponses);

	/** 적용한 프리셋 이름을 반환한다. 채널이나 응답을 직접 고쳤으면 Custom이다. */
	std::string_view GetCollisionPresetName() const { return collisionPresetName; }

	/**
	 * 다른 콜라이더와 겹침이 시작될 때 실행할 함수를 추가한다. 여러 개를 추가하면 추가 순서로 실행한다.
	 * 빈 함수는 추가하지 않고 false를 반환한다. 겹침 알림을 받는 함수 안에서는 호출하지 않는다.
	 */
	bool BindBeginOverlap(std::function<void(const OverlapInfo&)> callback);

	/** 겹침이 끝날 때 실행할 함수를 추가한다. 규칙은 BindBeginOverlap과 같다. */
	bool BindEndOverlap(std::function<void(const OverlapInfo&)> callback);

	/** BindBeginOverlap으로 추가한 함수를 추가 순서대로 실행한다. JoltPhysicsScene이 호출한다. */
	void NotifyBeginOverlap(const OverlapInfo& info) const;

	/** BindEndOverlap으로 추가한 함수를 추가 순서대로 실행한다. JoltPhysicsScene이 호출한다. */
	void NotifyEndOverlap(const OverlapInfo& info) const;

	/**
	 * 다른 콜라이더와 막는 접촉이 있는 동안 물리 갱신마다 실행할 함수를 추가한다. 여러 개를 추가하면 추가 순서로 실행한다.
	 * Kinematic 바디는 Move에서 부딪힐 때마다 기록해 그 프레임의 물리 갱신 끝에 실행한다.
	 * 빈 함수는 추가하지 않고 false를 반환한다. Hit 알림을 받는 함수 안에서는 호출하지 않는다.
	 */
	bool BindHit(std::function<void(const HitInfo&)> callback);

	/** BindHit으로 추가한 함수를 추가 순서대로 실행한다. JoltPhysicsScene이 호출한다. */
	void NotifyHit(const HitInfo& info) const;

	/** BindHit으로 추가한 함수가 있는지 반환한다. 양쪽 콜라이더 모두 없으면 물리 씬이 Hit을 기록하지 않는다. */
	bool HasHitCallbacks() const { return !hitCallbacks.empty(); }

protected:
	/** 객체 배율 scale을 적용한 이 콜라이더의 모양과, 객체 원점에서 모양 중심까지의 거리를 반환한다. */
	virtual PhysicsShapeSettings MakeScaledShape(const Vector3& scale) const = 0;

	/** true면 정적 바디나 센서 바디 대신 코드가 옮기는 Kinematic 바디를 쓴다. */
	virtual bool UsesKinematicBody() const { return false; }

	/**
	 * Kinematic 바디를 velocity(cm/s)로 deltaTime(초)만큼 옮기고 결과 위치를 객체 Transform에 쓴다. 회전과 배율은 유지한다.
	 * 루트 객체가 아니거나 Kinematic 바디를 만들 수 없거나 입력이 유효하지 않으면 nullopt다.
	 */
	std::optional<PhysicsMoveResult> MoveKinematicBody(const Vector3& velocityCmPerSecond, float deltaTime, const PhysicsMoveSettings& settings);

private:
	/** 정의된 채널에 대한 응답 중 가장 강한 값을 반환한다. */
	CollisionResponse GetStrongestResponse() const;

	CollisionChannel collisionChannel = CollisionChannel::WorldStatic;
	CollisionResponseContainer collisionResponses;
	// 마지막으로 적용한 프리셋 이름이다. 채널이나 응답을 직접 고쳤으면 Custom이다.
	std::string collisionPresetName;
	std::vector<std::function<void(const OverlapInfo&)>> beginOverlapCallbacks;
	std::vector<std::function<void(const OverlapInfo&)>> endOverlapCallbacks;
	std::vector<std::function<void(const HitInfo&)>> hitCallbacks;

	// 비소유. 컴포넌트 주소를 등록한 물리 씬이다.
	JoltPhysicsScene* registeredPhysicsScene = nullptr;
	// 바디 등록에 성공한 경우에만 이 씬에서 발급한 ID가 있다.
	std::optional<PhysicsBodyID> registeredBodyID;
	// 등록한 바디의 종류다. registeredBodyID가 있을 때만 의미가 있다.
	PhysicsBodyKind registeredBodyKind = PhysicsBodyKind::Static;
	// 마지막으로 정적 바디나 센서 바디 등록을 시도한 설정이다. 성공과 실패 모두 기록해 같은 입력은 다시 시도하지 않는다. 동적 바디일 때는 비어 있다.
	std::optional<PhysicsBodySettings> lastStaticBodySettings;
};
