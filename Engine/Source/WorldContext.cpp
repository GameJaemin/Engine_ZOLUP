#include "WorldContext.h"

#include "Renderer/RenderScene.h"
#include "World.h"

#include <utility>

WorldContext::WorldContext() = default;
WorldContext::~WorldContext() = default;

void WorldContext::SetWorld(std::unique_ptr<World> newWorld)
{
	if (world)
	{
		// 내보내는 World의 플레이를 먼저 끝낸다.
		world->EndPlay();
		// 다음 World가 공용 조명 슬롯을 다시 연결하도록 파괴 전에 비운다.
		world->GetRenderScene().ReleaseLightData();
	}
	world = std::move(newWorld);
}
