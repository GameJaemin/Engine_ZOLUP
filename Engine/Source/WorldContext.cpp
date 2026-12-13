#include "WorldContext.h"

#include "Core/Log.h"
#include "Paths.h"
#include "Renderer/RenderScene.h"
#include "Scene/LevelLoader.h"
#include "World.h"

#include <algorithm>
#include <filesystem>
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

std::uint64_t WorldContext::SubscribeWorldReplacing(std::function<void(World& oldWorld, World& newWorld)> callback)
{
	if (isNotifyingReplacing || !callback || nextReplacingSubscriptionId == 0) { return 0; }

	const std::uint64_t subscriptionId = nextReplacingSubscriptionId++;
	replacingSubscriptions.push_back({ subscriptionId, std::move(callback) });
	return subscriptionId;
}

void WorldContext::UnsubscribeWorldReplacing(std::uint64_t subscriptionId)
{
	if (subscriptionId == 0) { return; }

	const auto subscription = std::ranges::find(replacingSubscriptions, subscriptionId, &WorldReplacingSubscription::id);
	if (subscription == replacingSubscriptions.end()) { return; }

	// 실행 중인 콜백과 반복자가 유효하도록 알림이 끝날 때까지 자리만 유지한다.
	if (isNotifyingReplacing) { subscription->id = 0; }
	else { replacingSubscriptions.erase(subscription); }
}

void WorldContext::ProcessOpenRequest()
{
	if (!world) { return; }
	std::optional<LevelOpenRequest> request = world->TakePendingOpenRequest();
	if (!request) { return; }

	// LoadLevel은 실패 이유를 로그로 남기고 새 World를 빈 채로 둔다. 한 번도 그리지 않았으므로 그대로 버린다.
	std::filesystem::path absolutePath;
	// 에디터 Play에서 층을 옮겨도 에디터 Play World로 남도록 옛 World의 종류를 잇는다.
	std::unique_ptr<World> newWorld = std::make_unique<World>(world->GetWorldType());
	if (!Paths::GetAbsolutePath(request->levelPath, absolutePath) || !LoadLevel(absolutePath, *newWorld))
	{
		Log::Write(LogLevel::Error, "World", "Could not open the requested level: " + request->levelPath);
		// 지금 World를 유지하고, 요청한 게임 코드에 알린다.
		world->NotifyOpenLevelFailed(*request);
		return;
	}
	newWorld->SetOpenRequest(std::move(*request));

	isNotifyingReplacing = true;
	for (const WorldReplacingSubscription& subscription : replacingSubscriptions)
	{
		if (subscription.id != 0) { subscription.callback(*world, *newWorld); }
	}
	isNotifyingReplacing = false;
	std::erase_if(replacingSubscriptions, [](const WorldReplacingSubscription& subscription) { return subscription.id == 0; });

	// 옛 World의 EndPlay와 조명 슬롯 비우기는 SetWorld가 한다. 새 World는 같은 프레임의 엔진 갱신에서 BeginPlay를 받는다.
	SetWorld(std::move(newWorld));
}

bool WorldContext::ProcessQuitGameRequest()
{
	if (!world || !world->TakeQuitGameRequest()) { return false; }
	if (!quitGameHandler) { return true; }

	quitGameHandler();
	return false;
}
