#pragma once

#include "CollisionChannel.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

/** 프리셋이 채널 기본 응답과 다르게 정한 한 칸의 응답이다. */
struct ChannelResponse
{
	CollisionChannel channel = CollisionChannel::WorldStatic;
	CollisionResponse response = CollisionResponse::Block;
};

/** 이름 붙인 채널과 응답 묶음이다. 적지 않은 칸은 채널 기본 응답을 쓴다. */
struct CollisionPreset
{
	std::string name;
	CollisionChannel channel = CollisionChannel::WorldStatic;
	std::vector<ChannelResponse> customResponses;
};

// 응답을 직접 고친 콜라이더의 프리셋 이름이다. 이 이름으로는 프리셋을 정의할 수 없다.
inline constexpr std::string_view CustomCollisionPresetName = "Custom";

/**
 * 충돌 채널의 이름과 기본 응답, 프리셋을 보관한다. Engine이 하나를 소유하고 Get으로 접근한다.
 * 엔진 채널 넷은 기본 응답 Block으로, 엔진 프리셋 여섯 개와 함께 생성할 때 정의된다.
 */
class CollisionProfile
{
public:
	CollisionProfile();
	~CollisionProfile();

	CollisionProfile(const CollisionProfile&) = delete;
	CollisionProfile& operator=(const CollisionProfile&) = delete;
	CollisionProfile(CollisionProfile&&) = delete;
	CollisionProfile& operator=(CollisionProfile&&) = delete;

	/** Engine이 소유한 인스턴스를 반환한다. Engine이 없을 때는 호출하지 않는다. */
	static CollisionProfile& Get();

	/**
	 * 게임 채널을 정의한다. Engine::Initialize가 부르는 게임 등록 함수 안에서, 콜라이더가 만들어지기 전에 부른다.
	 * 엔진 칸, 범위 밖 칸, 이미 정의한 칸, 빈 이름, 이미 쓰는 이름, 정의되지 않은 응답이면 경고를 남기고 false다.
	 */
	bool DefineChannel(CollisionChannel channel, std::string_view name, CollisionResponse defaultResponse);

	/** 이름이 정의된 칸인지 반환한다. */
	bool IsChannelDefined(CollisionChannel channel) const;

	/** 칸의 이름을 반환한다. 정의되지 않은 칸이면 빈 문자열이다. */
	std::string_view GetChannelName(CollisionChannel channel) const;

	/** 칸의 기본 응답을 반환한다. channel은 정의된 칸이어야 한다. */
	CollisionResponse GetDefaultResponse(CollisionChannel channel) const;

	/** 정의된 칸은 기본 응답, 정의되지 않은 칸은 Ignore로 채운 응답을 반환한다. */
	CollisionResponseContainer MakeDefaultResponses() const;

	/**
	 * 게임 프리셋을 정의한다. 호출 시점은 DefineChannel과 같고, 게임 채널을 쓰려면 그 채널을 먼저 정의한다.
	 * 빈 이름, Custom, 이미 있는 이름, 정의되지 않은 채널, 같은 칸을 두 번 적은 경우, 정의되지 않은 응답이면 경고를 남기고 false다.
	 */
	bool DefinePreset(CollisionPreset preset);

	/** 이름으로 프리셋을 찾는다. 없으면 nullptr이다. 반환한 주소는 다음 DefinePreset 호출 전까지만 유효하다. */
	const CollisionPreset* FindPreset(std::string_view name) const;

	/** 정의된 프리셋을 정의 순서로 반환한다. 엔진 프리셋이 먼저다. 반환한 참조는 다음 DefinePreset 호출 전까지만 유효하다. */
	const std::vector<CollisionPreset>& GetPresets() const { return presets; }

private:
	struct ChannelDefinition
	{
		// 비어 있으면 정의되지 않은 칸이다.
		std::string name;
		CollisionResponse defaultResponse = CollisionResponse::Ignore;
	};

	std::array<ChannelDefinition, MaxCollisionChannelCount> channels;
	std::vector<CollisionPreset> presets;

	static CollisionProfile* instance;
};
