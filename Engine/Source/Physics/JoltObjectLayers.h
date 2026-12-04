#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>

namespace JoltObjectLayers
{
	inline constexpr JPH::ObjectLayer Static = 0;
	// 코드가 옮기는 Kinematic 바디(CharacterVirtual)의 충돌 검사가 쓴다.
	inline constexpr JPH::ObjectLayer Kinematic = 1;
	inline constexpr JPH::ObjectLayer Dynamic = 2;
	// 막지 않고 겹침만 알리는 센서 바디가 쓴다.
	inline constexpr JPH::ObjectLayer Sensor = 3;
	inline constexpr JPH::uint Count = 4;
}

/**
 * JoltRuntime 초기화 뒤 생성한다. Static은 Kinematic 및 Dynamic과, Dynamic은 Kinematic 및 Dynamic과 충돌 검사한다.
 * Sensor는 Kinematic, Dynamic 및 다른 Sensor와 검사하고 Static과는 검사하지 않는다.
 */
class JoltObjectLayerPairFilter final : public JPH::ObjectLayerPairFilterTable
{
public:
	JoltObjectLayerPairFilter();
};
