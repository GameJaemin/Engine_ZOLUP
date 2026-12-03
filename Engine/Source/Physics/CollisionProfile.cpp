#include "CollisionProfile.h"

#include "Core/Log.h"

#include <cassert>
#include <format>
#include <utility>

namespace
{
	/** 엔진 채널 넷 모두에 같은 응답을 적은 목록을 만든다. 엔진 프리셋 정의에 쓴다. */
	std::vector<ChannelResponse> MakeEngineChannelResponses(CollisionResponse response)
	{
		std::vector<ChannelResponse> responses;
		for (std::size_t index = 0; index < EngineCollisionChannelCount; ++index)
		{
			responses.push_back({ static_cast<CollisionChannel>(index), response });
		}
		return responses;
	}
}

CollisionProfile* CollisionProfile::instance = nullptr;

CollisionProfile::CollisionProfile()
{
	assert(instance == nullptr && "CollisionProfile은 한 번에 하나만 존재해야 한다.");
	instance = this;

	channels[static_cast<std::size_t>(CollisionChannel::WorldStatic)] = { "WorldStatic", CollisionResponse::Block };
	channels[static_cast<std::size_t>(CollisionChannel::WorldDynamic)] = { "WorldDynamic", CollisionResponse::Block };
	channels[static_cast<std::size_t>(CollisionChannel::Pawn)] = { "Pawn", CollisionResponse::Block };
	channels[static_cast<std::size_t>(CollisionChannel::PhysicsBody)] = { "PhysicsBody", CollisionResponse::Block };

	// 엔진 채널의 기본 응답이 Block이므로 Block 프리셋은 다른 칸을 적지 않는다. 게임 채널은 그 채널의 기본 응답을 쓴다.
	presets.push_back({ "NoCollision", CollisionChannel::WorldStatic, MakeEngineChannelResponses(CollisionResponse::Ignore) });
	presets.push_back({ "BlockAll", CollisionChannel::WorldStatic, {} });
	presets.push_back({ "OverlapAll", CollisionChannel::WorldStatic, MakeEngineChannelResponses(CollisionResponse::Overlap) });
	presets.push_back({ "BlockAllDynamic", CollisionChannel::WorldDynamic, {} });
	presets.push_back({ "OverlapAllDynamic", CollisionChannel::WorldDynamic, MakeEngineChannelResponses(CollisionResponse::Overlap) });
	presets.push_back({ "PhysicsActor", CollisionChannel::PhysicsBody, {} });
}

CollisionProfile::~CollisionProfile()
{
	if (instance == this) { instance = nullptr; }
}

CollisionProfile& CollisionProfile::Get()
{
	assert(instance != nullptr && "CollisionProfile이 없을 때 Get을 호출했다.");
	return *instance;
}

bool CollisionProfile::DefineChannel(CollisionChannel channel, std::string_view name, CollisionResponse defaultResponse)
{
	const std::size_t index = static_cast<std::size_t>(channel);
	if (index < EngineCollisionChannelCount || index >= MaxCollisionChannelCount)
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Channel {} is not a game channel slot", index));
		return false;
	}
	if (!channels[index].name.empty())
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Channel {} is already defined as {}", index, channels[index].name));
		return false;
	}
	if (name.empty())
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Channel {} name is empty", index));
		return false;
	}
	if (defaultResponse > CollisionResponse::Block)
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Channel {} default response is invalid", name));
		return false;
	}
	for (const ChannelDefinition& definition : channels)
	{
		if (definition.name == name)
		{
			Log::Write(LogLevel::Warning, "Collision", std::format("Channel name {} is already used", name));
			return false;
		}
	}

	channels[index] = { std::string(name), defaultResponse };
	return true;
}

bool CollisionProfile::IsChannelDefined(CollisionChannel channel) const
{
	const std::size_t index = static_cast<std::size_t>(channel);
	return index < MaxCollisionChannelCount && !channels[index].name.empty();
}

std::string_view CollisionProfile::GetChannelName(CollisionChannel channel) const
{
	if (!IsChannelDefined(channel)) { return {}; }
	return channels[static_cast<std::size_t>(channel)].name;
}

CollisionResponse CollisionProfile::GetDefaultResponse(CollisionChannel channel) const
{
	assert(IsChannelDefined(channel));
	return channels[static_cast<std::size_t>(channel)].defaultResponse;
}

CollisionResponseContainer CollisionProfile::MakeDefaultResponses() const
{
	CollisionResponseContainer responses;
	for (std::size_t index = 0; index < MaxCollisionChannelCount; ++index)
	{
		const ChannelDefinition& definition = channels[index];
		const CollisionResponse response = definition.name.empty() ? CollisionResponse::Ignore : definition.defaultResponse;
		responses.SetResponse(static_cast<CollisionChannel>(index), response);
	}
	return responses;
}

bool CollisionProfile::DefinePreset(CollisionPreset preset)
{
	if (preset.name.empty())
	{
		Log::Write(LogLevel::Warning, "Collision", "Preset name is empty");
		return false;
	}
	if (preset.name == CustomCollisionPresetName || FindPreset(preset.name) != nullptr)
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Preset name {} is reserved or already used", preset.name));
		return false;
	}
	if (!IsChannelDefined(preset.channel))
	{
		Log::Write(LogLevel::Warning, "Collision", std::format("Preset {} uses undefined channel {}", preset.name, static_cast<int>(preset.channel)));
		return false;
	}

	std::array<bool, MaxCollisionChannelCount> written{};
	for (const ChannelResponse& custom : preset.customResponses)
	{
		if (!IsChannelDefined(custom.channel) || custom.response > CollisionResponse::Block)
		{
			Log::Write(LogLevel::Warning, "Collision", std::format("Preset {} has an invalid response for channel {}", preset.name, static_cast<int>(custom.channel)));
			return false;
		}

		const std::size_t index = static_cast<std::size_t>(custom.channel);
		if (written[index])
		{
			Log::Write(LogLevel::Warning, "Collision", std::format("Preset {} writes channel {} twice", preset.name, index));
			return false;
		}
		written[index] = true;
	}

	presets.push_back(std::move(preset));
	return true;
}

const CollisionPreset* CollisionProfile::FindPreset(std::string_view name) const
{
	for (const CollisionPreset& preset : presets)
	{
		if (preset.name == name) { return &preset; }
	}
	return nullptr;
}
