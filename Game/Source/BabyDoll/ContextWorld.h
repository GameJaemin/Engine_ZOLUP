#pragma once

#include "World.h"
#include "WorldContext.h"

#include <cstddef>
#include <memory>
#include <utility>

/**
 * unique_ptr<World>처럼 쓰는 게임 측 World 보관함이다.
 * Bind로 엔진의 WorldContext에 연결하면 World를 그 칸이 소유해, 엔진 Viewport가 이 World를 그릴 수 있다.
 * 연결 전(엔진 없는 테스트 등)에는 직접 소유한다. 엔진 코드는 바꾸지 않는다.
 */
class ContextWorld
{
  public:
	ContextWorld() = default;
	ContextWorld(const ContextWorld &) = delete;
	ContextWorld &operator=(const ContextWorld &) = delete;

	/** 칸에 연결한다. 들고 있던 World는 칸으로 옮긴다. 칸은 이 보관함을 쓰는 동안 살아 있어야 한다. */
	void Bind(WorldContext *newContext)
	{
		if (newContext == context)
		{
			return;
		}
		std::unique_ptr<World> current = Release();
		context = newContext;
		Store(std::move(current));
	}

	void Borrow(World *value) { borrowed = value; }
	bool IsBorrowed() const { return borrowed != nullptr; }

	WorldContext *GetContext() const { return context; }

	ContextWorld &operator=(std::unique_ptr<World> newWorld)
	{
		Store(std::move(newWorld));
		return *this;
	}
	ContextWorld &operator=(std::nullptr_t)
	{
		Store(nullptr);
		return *this;
	}
	void reset()
	{
		if (borrowed)
		{
			borrowed = nullptr;
		}
		else
		{
			Store(nullptr);
		}
	}

	World *get() const { return borrowed ? borrowed : context != nullptr ? context->GetWorld()
																		 : local.get(); }
	World *operator->() const { return get(); }
	World &operator*() const { return *get(); }
	explicit operator bool() const { return get() != nullptr; }

  private:
	void Store(std::unique_ptr<World> newWorld)
	{
		if (context != nullptr)
		{
			context->SetWorld(std::move(newWorld));
		}
		else
		{
			local = std::move(newWorld);
		}
	}

	// 칸에 연결돼 있으면 칸에서 World를 꺼낼 수 없으므로 비우기만 한다. 연결 전 소유분만 옮긴다.
	std::unique_ptr<World> Release()
	{
		if (context == nullptr)
		{
			return std::move(local);
		}
		context->SetWorld(nullptr);
		return nullptr;
	}

	World *borrowed = nullptr;
	WorldContext *context = nullptr;
	std::unique_ptr<World> local;
};
