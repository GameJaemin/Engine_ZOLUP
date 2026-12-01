#pragma once

#include <memory>

class World;

/**
 * World 하나를 담는 엔진의 칸이다. Engine::CreateWorldContext로 만들고 Engine이 소유한다.
 * 프레임을 넘어 World를 보는 쪽은 World 대신 이 칸을 가리킨다. 메인 스레드에서 사용한다.
 */
class WorldContext
{
public:
	WorldContext();
	~WorldContext();

	WorldContext(const WorldContext&) = delete;
	WorldContext& operator=(const WorldContext&) = delete;
	WorldContext(WorldContext&&) = delete;
	WorldContext& operator=(WorldContext&&) = delete;

	/** 기존 World를 정리해 파괴하고 newWorld를 소유한다. nullptr이면 칸을 비운다. 렌더러가 초기화된 동안 호출한다. */
	void SetWorld(std::unique_ptr<World> newWorld);

	/** 칸이 비어 있으면 nullptr다. 다음 SetWorld까지 빌린다. */
	World* GetWorld() { return world.get(); }
	const World* GetWorld() const { return world.get(); }

private:
	std::unique_ptr<World> world;
};
