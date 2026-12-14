#pragma once

#include "GameplaySpace.h"
#include "Physics/CollisionChannel.h"
#include <string_view>
#include <vector>

class World;
class GameObject;

/**
 * 맵 아트(벽·바닥·소품 메시)에 붙인 엔진 BoxColliderComponent를 게임 충돌(GameplaySpace)로 읽는다.
 * 콜라이더의 충돌 프리셋이 역할을 정한다.
 * - SceneryWall: 막고 소리도 막는 벽.
 * - SceneryProp: 막지만 소리는 통과하는 소품(선반·진열장·가구).
 * - SceneryFloor: 윗면을 걸을 수 있는 바닥(채널 Ground). 막지는 않는다.
 * 다른 프리셋의 콜라이더(상호작용 트리거, 물리 소품, 문 등 기능 프리팹)는 건드리지 않는다.
 * 이 콜라이더들은 GameplaySpace가 맡으므로 Play의 물리 바디 예산에 세지 않는다.
 */
namespace SceneryCollision
{
	inline constexpr std::string_view WallPreset = "SceneryWall";
	inline constexpr std::string_view PropPreset = "SceneryProp";
	inline constexpr std::string_view FloorPreset = "SceneryFloor";
	// 게임 채널: 바닥 콜라이더가 속하는 채널과, 소리를 막는지 나타내는 채널이다.
	// 기본 응답은 Ignore라 기존 콜라이더(트리거 등)의 동작은 바뀌지 않는다.
	inline constexpr CollisionChannel GroundChannel = static_cast<CollisionChannel>(EngineCollisionChannelCount);
	inline constexpr CollisionChannel SoundChannel = static_cast<CollisionChannel>(EngineCollisionChannelCount + 1);

	/** 게임 채널과 세 프리셋을 정의한다. 게임 컴포넌트 등록 중에 부른다. 이미 정의돼 있으면 그대로 성공이다. */
	bool Register();

	struct Boxes
	{
		std::vector<PrototypeObstacle> obstacles;
		std::vector<GroundPatch> ground;
	};

	/** object가 위 세 프리셋 중 하나의 BoxColliderComponent를 가졌는지 반환한다. */
	bool IsScenery(const GameObject& object);
	/** world에서 켜져 있는 배경 콜라이더를 모두 모아 장애물과 바닥 패치로 바꾼다. */
	Boxes Collect(const World& world);
	/** 모은 상자를 space 끝에 붙인다. 기존 장애물 번호는 바뀌지 않는다. */
	void Append(const Boxes& boxes, GameplaySpace& space);
}
