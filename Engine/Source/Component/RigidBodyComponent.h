#pragma once

#include "Component.h"

/** 같은 객체의 BoxColliderComponent를 동적 바디로 시뮬레이션할지 정한다. 바디는 BoxColliderComponent가 등록하고 해제한다. */
class RigidBodyComponent final : public Component
{
public:
	/** 동적 바디로 시뮬레이션할지 반환한다. 기본값은 true다. */
	bool IsSimulatingPhysics() const { return simulatePhysics; }

	/** 시뮬레이션 여부를 저장한다. 다음 물리 갱신에서 같은 객체의 BoxColliderComponent가 맞는 바디를 다시 만든다. */
	void SetSimulatePhysics(bool enabled) { simulatePhysics = enabled; }

	/** 같은 객체의 BoxColliderComponent가 등록한 동적 바디가 있는지 반환한다. */
	bool HasDynamicBody() const;

	/** 같은 객체의 BoxColliderComponent가 등록한 동적 바디를 해제한다. 없으면 바로 반환한다. */
	void UnregisterDynamicBody();

private:
	bool simulatePhysics = true;
};
