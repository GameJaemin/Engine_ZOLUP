#pragma once

#include <array>
#include <cassert>
#include <cstddef>

/**
 * 콜라이더가 속한 종류다. 상대 콜라이더는 이 값을 보고 응답을 고른다.
 * 값은 0부터 MaxCollisionChannelCount - 1까지의 칸 번호다. 아래에 이름이 없는 칸은 게임이 쓰는 자리다.
 */
enum class CollisionChannel : unsigned char
{
	// 움직이지 않는 지형과 벽이다.
	WorldStatic,
	// 물리 시뮬레이션이 아닌 방식으로 움직이는 것과 감지 영역이다.
	WorldDynamic,
	// 캐릭터다.
	Pawn,
	// 물리 시뮬레이션으로 움직이는 것이다.
	PhysicsBody
};

// 엔진이 이름을 정한 채널의 개수다. 이 번호부터는 게임용 칸이다.
inline constexpr std::size_t EngineCollisionChannelCount = 4;
// 채널별 반응 여부를 32비트 정수 하나에 담을 수 있는 크기다.
inline constexpr std::size_t MaxCollisionChannelCount = 32;

/** 상대 채널에 대한 응답이다. 뒤에 있는 값일수록 강하다. 두 콜라이더가 만나면 서로의 응답 중 약한 쪽을 따른다. */
enum class CollisionResponse : unsigned char
{
	// 아무 일도 일어나지 않는다.
	Ignore,
	// 막지 않고 겹침만 알린다.
	Overlap,
	// 막는다.
	Block
};

/** 채널마다 하나씩 가진 응답이다. 처음에는 모든 채널에 Block이다. */
class CollisionResponseContainer
{
public:
	CollisionResponseContainer() { responses.fill(CollisionResponse::Block); }

	/** channel은 MaxCollisionChannelCount보다 작아야 한다. */
	CollisionResponse GetResponse(CollisionChannel channel) const
	{
		assert(static_cast<std::size_t>(channel) < MaxCollisionChannelCount);
		return responses[static_cast<std::size_t>(channel)];
	}

	/** channel은 MaxCollisionChannelCount보다 작아야 한다. */
	void SetResponse(CollisionChannel channel, CollisionResponse response)
	{
		assert(static_cast<std::size_t>(channel) < MaxCollisionChannelCount);
		responses[static_cast<std::size_t>(channel)] = response;
	}

private:
	std::array<CollisionResponse, MaxCollisionChannelCount> responses;
};
