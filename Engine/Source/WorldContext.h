#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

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

	/** 엔진이 이 칸의 World를 갱신하는지다. 기본은 true다. false면 엔진은 이 칸의 World에 BeginPlay와 Update를 부르지 않고 그 World의 소리를 멈춘다. */
	bool IsRunning() const { return isRunning; }

	/** 편집 중인 World나 일시정지한 World의 칸은 false로 둔다. 다음 프레임의 갱신부터 적용된다. */
	void SetRunning(bool running) { isRunning = running; }

	/**
	 * 엔진이 OpenLevel 요청으로 이 칸의 World를 바꾸기 직전(옛 World의 EndPlay 전)에 알린다. 등록 순서대로 부른다.
	 * SetWorld를 직접 부르는 교체는 알리지 않는다. 콜백은 두 World를 보관하거나 이 칸의 World를 바꾸거나 예외를 내보내지 않는다.
	 * 칸 안에서 유효한 구독 번호를 반환하며, 빈 콜백이나 알림 중이면 0을 반환한다.
	 */
	std::uint64_t SubscribeWorldReplacing(std::function<void(World& oldWorld, World& newWorld)> callback);
	/** 해제는 알림 중에도 즉시 적용한다. 0이나 이미 해제된 번호는 무시한다. */
	void UnsubscribeWorldReplacing(std::uint64_t subscriptionId);

	/**
	 * 지금 World에 남은 OpenLevel 요청을 처리한다. 엔진이 이 칸을 갱신하기 전에 부른다.
	 * 새 World를 읽고 알린 뒤 바꾼다. 읽지 못하면 로그를 남기고 지금 World를 유지한다.
	 */
	void ProcessOpenRequest();

	/**
	 * 이 칸의 World가 RequestQuitGame을 부르면 엔진이 대신 부를 함수다. 비어 있으면 엔진이 프로그램을 끝낸다(Engine::RequestExit).
	 * 에디터 Play 칸처럼 프로그램이 아니라 Play만 끝내야 하는 칸이 정한다. 콜백은 이 칸의 World를 바꾸지 않는다.
	 */
	void SetQuitGameHandler(std::function<void()> handler) { quitGameHandler = std::move(handler); }

	/** 지금 World에 남은 RequestQuitGame 요청을 처리 함수에 넘긴다. 요청이 있었는데 처리 함수가 없으면 true를 반환한다. */
	bool ProcessQuitGameRequest();
private:
	struct WorldReplacingSubscription
	{
		std::uint64_t id;
		std::function<void(World&, World&)> callback;
	};

	std::unique_ptr<World> world;
	bool isRunning = true;
	std::vector<WorldReplacingSubscription> replacingSubscriptions;
	std::uint64_t nextReplacingSubscriptionId = 1;
	// 알림 중 해제는 번호만 0으로 바꾸고 끝난 뒤 지운다.
	bool isNotifyingReplacing = false;
	std::function<void()> quitGameHandler;
};
