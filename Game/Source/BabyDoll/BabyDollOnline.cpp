#include "BabyDollOnline.h"

#include "BabyDollApplication.h"
#include "BabyDollV4.h"
#include "CheckpointIO.h"
#include "ContentSceneState.h"
#include "HandInventoryComponent.h"
#include "VoxelDollComponent.h"
#include "Component/CameraComponent.h"
#include "Component/RigidBodyComponent.h"
#include <rapidjson/document.h>
#include "HeartComponent.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "StitchBrainComponent.h"
#include "TraversalComponent.h"
#include "ProximityLightComponent.h"

#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "Paths.h"
#include "World.h"
#include "GameObject.h"

#include <imgui.h>
#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace
{
	constexpr float FixedStep = BabyDollApplication::SimulationStep;
	// 참가자가 이보다 많은 틱을 쌓아 두면 따라잡기 위해 한 프레임에 더 실행한다(약 50ms).
	constexpr std::size_t GuestCatchUpTicks = 6;
	// 상태 해시를 비교하는 간격(틱). 120틱 = 1초.
	constexpr std::uint32_t HashInterval = 60;
	constexpr ImU32 OnlineCyan = IM_COL32(105, 219, 224, 255);
	constexpr ImU32 OnlineRed = IM_COL32(255, 92, 102, 255);

	double NowSeconds()
	{
		using Clock = std::chrono::steady_clock;
		static const Clock::time_point origin = Clock::now();
		return std::chrono::duration<double>(Clock::now() - origin).count();
	}

	struct Fnv
	{
		std::uint64_t value = 1469598103934665603ull;
		void Bytes(const void* data, std::size_t size)
		{
			const auto* bytes = static_cast<const std::uint8_t*>(data);
			for (std::size_t index = 0; index < size; ++index)
			{
				value ^= bytes[index];
				value *= 1099511628211ull;
			}
		}
		template <typename T> void Value(const T& item) { Bytes(&item, sizeof(T)); }
		void Text(const std::string& text) { Bytes(text.data(), text.size()); }
		bool File(const std::filesystem::path& path)
		{
			std::ifstream stream(path, std::ios::binary);
			if (!stream) { return false; }
			std::vector<char> buffer(1 << 20);
			while (stream)
			{
				stream.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
				Bytes(buffer.data(), static_cast<std::size_t>(stream.gcount()));
			}
			return true;
		}
	};

	/** 실행 파일과 BabyDoll 콘텐츠 JSON이 같아야 두 PC의 시뮬레이션이 같다. 그 지문을 만든다. */
	std::string ComputeFingerprint()
	{
		Fnv hash;
		wchar_t executable[MAX_PATH] = {};
		if (GetModuleFileNameW(nullptr, executable, MAX_PATH) > 0) { hash.File(executable); }
		std::filesystem::path content;
		if (Paths::GetAbsolutePath("Game/Content/BabyDoll", content))
		{
			std::vector<std::filesystem::path> files;
			std::error_code error;
			for (std::filesystem::recursive_directory_iterator it(content, error), end; !error && it != end; it.increment(error))
			{
				if (it->is_regular_file() && it->path().extension() == ".json") { files.push_back(it->path()); }
			}
			std::sort(files.begin(), files.end());
			for (const auto& file : files)
			{
				hash.Text(std::filesystem::relative(file, content).generic_string());
				hash.File(file);
			}
		}
		char text[32];
		std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(hash.value));
		return text;
	}

	std::vector<std::uint8_t> Message(OnlineMessage type)
	{
		NetWriter writer;
		writer.U8(static_cast<std::uint8_t>(type));
		return writer.bytes;
	}

	void WriteTick(NetWriter& writer, std::uint32_t number, const OnlineTick& tick)
	{
		writer.U8(static_cast<std::uint8_t>(OnlineMessage::Tick));
		writer.U32(number);
		writer.U8(static_cast<std::uint8_t>((tick.interact ? 1 : 0) | (tick.interactHeld ? 2 : 0) | (tick.pulse ? 4 : 0)));
		writer.F32(tick.lookYaw);
		writer.F32(tick.lookPitch);
		const std::size_t count = (std::min)(tick.feet.size(), std::size_t{ 200 });
		writer.U8(static_cast<std::uint8_t>(count));
		for (std::size_t index = 0; index < count; ++index) { writer.U8(static_cast<std::uint8_t>(tick.feet[index])); }
	}

	bool IsForeground()
	{
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		return process == GetCurrentProcessId();
	}
}

namespace
{
	constexpr std::size_t V4StateLimit = 512 * 1024;
	constexpr std::size_t V4FragmentSize = 900;
	void WriteLongText(NetWriter& writer, const std::string& value)
	{
		writer.U32(static_cast<std::uint32_t>(value.size()));
		writer.bytes.insert(writer.bytes.end(), value.begin(), value.end());
	}
	std::string ReadLongText(NetReader& reader, bool& valid)
	{
		const std::uint32_t count = reader.U32();
		if (!reader.Ok() || count > V4StateLimit) { valid = false; return {}; }
		std::string result(count, '\0');
		for (char& value : result) { value = static_cast<char>(reader.U8()); }
		valid = valid && reader.Ok();
		return result;
	}
	void WriteVector(NetWriter& writer, const Vector3& value)
	{
		writer.F32(value.x); writer.F32(value.y); writer.F32(value.z);
	}
	Vector3 ReadVector(NetReader& reader)
	{
		const float x = reader.F32(), y = reader.F32(), z = reader.F32();
		return {x, y, z};
	}
	void WriteTransform(NetWriter& writer, const Transform& value)
	{
		WriteVector(writer, value.position);
		writer.F32(value.rotation.x); writer.F32(value.rotation.y); writer.F32(value.rotation.z); writer.F32(value.rotation.w);
		WriteVector(writer, value.scale);
	}
	Transform ReadTransform(NetReader& reader)
	{
		Transform value;
		value.position = ReadVector(reader);
		const float x = reader.F32(), y = reader.F32(), z = reader.F32(), w = reader.F32();
		value.rotation = {x, y, z, w}; value.scale = ReadVector(reader);
		return value;
	}
	std::uint64_t HashBytes(const std::vector<std::uint8_t>& bytes)
	{
		Fnv hash; hash.Bytes(bytes.data(), bytes.size()); return hash.value;
	}
	bool ValidV4State(const PrototypeCheckpoint& state)
	{
		rapidjson::Document document; document.Parse(state.v4State.c_str());
		if (document.HasParseError() || !document.IsObject() || !document.HasMember("shutter") || !document["shutter"].IsBool()
			|| !document.HasMember("deaths") || !document["deaths"].IsInt() || document["deaths"].GetInt() < 0
			|| !document.HasMember("ignored") || !document["ignored"].IsInt() || document["ignored"].GetInt() < 0
			|| !document.HasMember("monsters") || !document["monsters"].IsArray() || document["monsters"].Size() != 2
			|| !document.HasMember("doors") || !document["doors"].IsArray() || document["doors"].Size() > 4096) { return false; }
		for (const rapidjson::Value& row : document["monsters"].GetArray())
		{
			if (row.IsNull()) { continue; }
			if (!row.IsArray() || (row.Size() != 19 && row.Size() != 31)) { return false; }
			for (rapidjson::SizeType i = 0; i < row.Size(); ++i)
			{
				const rapidjson::Value& number = row[i];
				if (!number.IsNumber() || !std::isfinite(number.GetDouble()) || std::abs(number.GetDouble()) > (i == 26 ? 9007199254740991.0 : 100000.0)) { return false; }
			}
			if (row[10].GetDouble() < 0 || row[10].GetDouble() > 2 || row[11].GetDouble() < 0 || row[11].GetDouble() > 5 || row[12].GetDouble() < 0 || row[12].GetDouble() > 4095) { return false; }
		}
		for (const rapidjson::Value& row : document["doors"].GetArray())
		{
			if (!row.IsArray() || row.Size() != 2 || !row[0].IsNumber() || !std::isfinite(row[0].GetDouble()) || row[0].GetDouble() < 0 || !row[1].IsInt() || row[1].GetInt() < 0) { return false; }
		}
		const int floor = state.playerPosition.y < -1 ? 0 : 1;
		if (document["monsters"][floor].IsNull() || (document["shutter"].GetBool() && floor == 1)) { return false; }
		return true;
	}
}

void BabyDollApplication::ConfigureOnlineLaunch(const BabyDollOnlineLaunch& launch)
{
	onlineLaunch = std::make_unique<BabyDollOnlineLaunch>(launch);
}

bool BabyDollApplication::OnlineActive() const { return online != nullptr; }
bool BabyDollApplication::OnlineGuest() const { return online && online->net.GetRole() == NetRole::Guest; }
bool BabyDollApplication::OnlineAutoTest() const { return online && online->launch.autoTest; }

bool BabyDollApplication::OnlineAudioLive() const
{
	if (!online) { return captured; }
	if (OnlineGuest()) { return online->started && !paused; }
	return captured || OnlineAutoTest();
}

bool BabyDollApplication::OpenOnline(bool host)
{
	auto session = std::make_unique<BabyDollOnline>();
	if (onlineLaunch) { session->launch = *onlineLaunch; }
	session->now = NowSeconds();
	session->createdAt = session->now;
	session->fingerprint = ComputeFingerprint();
	if (v4)
	{
		Fnv identity; identity.Text(session->fingerprint); identity.Text("native-v4-authoritative-1"); identity.Text(nativeNetworkIdentity); identity.Text(ContentFingerprint(contentScene->document));
		identity.Value(v4->assistMode); identity.Value(v4->assistDeathCount); identity.Value(v4->assistIgnoreCount); identity.Value(v4->assistWrongSoundScale); identity.Value(v4MapViewPause);
		char value[32]; std::snprintf(value, sizeof(value), "%016llx", static_cast<unsigned long long>(identity.value)); session->fingerprint = value;
	}
	session->localAddresses = BabyDollNet::LocalAddresses();
	const bool opened = host ? session->net.StartHost() : session->net.StartGuest();
	if (!opened)
	{
		toast = "Online: " + session->net.GetError();
		toastTime = 5.0f;
		Log::Write(LogLevel::Error, "BabyDollNet", toast);
		return false;
	}
	session->status = host ? "Waiting for the partner PC to join..." : "Searching for hosts on this network...";
	online = std::move(session);
	if (v4 && !host)
	{
		for (const auto& object : world->GetGameObjects()) { if (auto* body = object->GetComponent<RigidBodyComponent>()) { body->SetSimulatePhysics(false); body->UnregisterDynamicBody(); } }
	}
	onlineMode = true;
	soloControls = false;
	freeMove = false;
	paused = true;
	SetCaptured(false);
	Log::Write(LogLevel::Info, "BabyDollNet", std::string(host ? "Host" : "Guest") + " build fingerprint " + online->fingerprint);
	return true;
}

void BabyDollApplication::LeaveOnline()
{
	if (v4)
	{
		for (const auto& object : world->GetGameObjects()) { if (auto* body = object->GetComponent<RigidBodyComponent>()) { body->SetSimulatePhysics(true); } }
	}
	online.reset();
	paused = true;
	SetCaptured(false);
	toast = "Left online session.";
	toastTime = 3.0f;
}

void BabyDollApplication::SetOnlineCaptured(bool value)
{
	if (value && (OnlineAutoTest() || !IsForeground())) { return; }
	SetCaptured(value);
}

void BabyDollApplication::StartOnlineRun()
{
	BabyDollOnline& o = *online;
	ResetRun(false);
	grayboxReview = false;
	inspect = false;
	paused = false;
	o.started = true;
	o.tick = 0;
	o.lookYaw = o.lookPitch = 0.0f;
	o.desync = false;
	o.hashChecks = 0;
	o.startedAt = o.now;
	if (o.autoStartedAt < 0) { o.autoStartedAt = o.now; }
	o.nextStateAt = 0; o.hasRemoteCamera = false; o.audioEvents.clear();
	o.nextBotFoot = o.now + (OnlineGuest() ? 0.32 : 0.1);
	if (!OnlineGuest())
	{
		o.net.Send(Message(OnlineMessage::Start));
		o.sentPaused = false;
		o.status = "Playing with " + o.net.GetPeerAddress();
	}
	else { o.status = "Playing. Host: " + o.net.GetPeerAddress(); }
	SetOnlineCaptured(true);
	if (v4 && !OnlineGuest()) { SendV4OnlineState(); }
}

void BabyDollApplication::RunOnlineTick(const OnlineTick& tick)
{
	// 로컬 경로와 같은 계산을 하되, 시야는 프레임이 아니라 틱 단위로 적용해 두 PC가 같은 값을 얻는다.
	if (player->GetMode() != PlayerMode::Caught && !traversal->UsesFixedCamera())
	{
		orbit->LookDegrees(tick.lookYaw, tick.lookPitch, FixedStep, config);
	}
	PrototypeCommand command;
	command.feet = tick.feet;
	command.interact = tick.interact;
	command.interactHeld = tick.interactHeld;
	command.pulse = tick.pulse;
	Simulate(v4 && evacuationMapOpen ? PrototypeCommand{} : command, FixedStep);
	// 로컬 경로처럼 대피도가 열린 틱에는 물리를 진행하지 않는다.
	if (!evacuationMapOpen || (v4 && !v4MapViewPause))
	{
		if (!nativeMap && !world->GetPhysicsScene().Update(FixedStep)) { physicsHealthy = false; }
		physicsProps.SyncSpace(*world, space);
	}
	++online->tick;
}

std::uint64_t BabyDollApplication::OnlineStateHash() const
{
	Fnv hash;
	hash.Value(player->GetPosition());
	hash.Value(player->GetYaw());
	hash.Value(player->GetMode());
	hash.Value(brain->GetPosition());
	hash.Value(brain->GetYaw());
	hash.Value(brain->GetState());
	hash.Value(heart->GetBPM());
	hash.Value(orbit->GetYaw());
	hash.Value(progress.stage);
	hash.Value(gameTime);
	for (const Transform& prop : physicsProps.Capture(*world)) { hash.Value(prop.position); }
	return hash.value;
}

void BabyDollApplication::HandleOnlineMessage(const std::vector<std::uint8_t>& message)
{
	BabyDollOnline& o = *online;
	NetReader reader(message);
	const OnlineMessage type = static_cast<OnlineMessage>(reader.U8());
	if (!OnlineGuest())
	{
		switch (type)
		{
		case OnlineMessage::Hello:
		{
			const std::uint32_t version = reader.U32();
			const std::string fingerprint = reader.Str();
			std::string reason;
			if (!reader.Ok()) { reason = "Malformed hello"; }
			else if (version != BabyDollNetConfig::ProtocolVersion) { reason = "Different online protocol version"; }
			else if (fingerprint != o.fingerprint) { reason = v4 ? "Different native map, editor settings, build or assets. Open the same map and settings on both PCs." : "Different game build or content. Copy the same build folder to both PCs."; }
			if (!reason.empty())
			{
				NetWriter writer;
				writer.U8(static_cast<std::uint8_t>(OnlineMessage::Reject));
				writer.Str(reason);
				o.net.Send(writer.bytes);
				o.status = "Refused partner: " + reason;
				++o.rejections;
				if (OnlineAutoTest() && o.launch.expectReject) { o.retryAt = o.now + .5; }
				Log::Write(LogLevel::Warning, "BabyDollNet", o.status);
				return;
			}
			o.peerReady = true;
			o.net.Send(Message(OnlineMessage::Welcome));
			// 새로 들어온 참가자는 진행 중인 판을 모르므로 처음부터 함께 시작한다.
			if (o.started) { o.started = false; paused = true; SetCaptured(false); }
			o.status = "Partner ready: " + o.net.GetPeerAddress() + ". Press Begin escape.";
			Log::Write(LogLevel::Info, "BabyDollNet", o.status);
			return;
		}
		case OnlineMessage::Input:
		{
			const std::uint8_t feet = reader.U8();
			const float yaw = reader.F32();
			const float pitch = reader.F32();
			if (!reader.Ok() || !o.peerReady || !o.started || paused || inspect || (v4 && evacuationMapOpen)) { return; }
			for (std::uint8_t index = 0; index < feet; ++index) { pending.feet.push_back(1); }
			if (std::isfinite(yaw) && std::isfinite(pitch))
			{
				o.lookYaw += std::clamp(yaw, -90.0f, 90.0f);
				o.lookPitch += std::clamp(pitch, -90.0f, 90.0f);
			}
			return;
		}
		case OnlineMessage::PauseRequest:
			o.pauseRequested = true;
			return;
		case OnlineMessage::StateAck:
		{
			const std::uint32_t id = reader.U32(); const std::uint64_t hash = reader.U64();
			if (!v4 || !reader.Ok() || !reader.AtEnd()) { return; }
			const auto expected = o.sentStates.find(id);
			if (expected != o.sentStates.end())
			{
				++o.hashChecks;
				if (expected->second != hash) { o.desync = true; o.desyncTick = o.tick; paused = true; }
				o.sentStates.erase(o.sentStates.begin(), std::next(expected));
			}
			return;
		}
		case OnlineMessage::Desync:
			o.desyncTick = reader.U32();
			if (!o.desync) { Log::Write(LogLevel::Error, "BabyDollNet", "Partner reported desync at tick " + std::to_string(o.desyncTick)); }
			o.desync = true;
			if (v4) { paused = true; }
			return;
		default:
			return;
		}
	}

	OnlineEvent event;
	event.type = type;
	switch (type)
	{
	case OnlineMessage::Welcome:
		o.peerReady = true;
		o.status = "Connected to " + o.net.GetPeerAddress() + ". Waiting for the host to begin.";
		return;
	case OnlineMessage::Reject:
	{
		const std::string reason = reader.Str();
		o.status = "Host refused: " + reason;
		Log::Write(LogLevel::Warning, "BabyDollNet", o.status);
		if (OnlineAutoTest() && o.launch.expectReject) { ++o.rejections; FinishOnlineAutoTest("expected mismatched map rejected"); }
		const std::string kept = o.status;
		o.net.Close();
		o.net.StartGuest();
		o.peerReady = false;
		o.status = kept;
		return;
	}
	case OnlineMessage::StateChunk:
	{
		if (!v4 || !o.peerReady || message.size() < 33) { return; }
		const std::uint32_t id = reader.U32(), tick = reader.U32();
		const std::uint16_t index = reader.U16(), count = reader.U16();
		const std::uint32_t total = reader.U32(); const std::uint64_t hash = reader.U64(), checksum = reader.U64();
		if (!reader.Ok() || total == 0 || total > V4StateLimit || count != (total + V4FragmentSize - 1) / V4FragmentSize || index >= count || id <= o.receivedStateID) { return; }
		const std::size_t expected = (std::min)(V4FragmentSize, static_cast<std::size_t>(total) - index * V4FragmentSize);
		if (message.size() != 33 + expected) { return; }
		if (index == 0)
		{
			o.assembling.clear(); o.assembling.reserve(total); o.assemblingID = id; o.assemblingTick = tick; o.assemblingNext = 0;
			o.assemblingCount = count; o.assemblingBytes = total; o.assemblingHash = hash; o.assemblingChecksum = checksum;
		}
		if (o.assemblingID != id || o.assemblingNext != index || o.assemblingCount != count || o.assemblingBytes != total || o.assemblingHash != hash || o.assemblingChecksum != checksum || o.assemblingTick != tick) { return; }
		for (std::size_t i = 0; i < expected; ++i) { o.assembling.push_back(reader.U8()); }
		++o.assemblingNext;
		if (o.assemblingNext == count)
		{
			if (o.assembling.size() != total || HashBytes(o.assembling) != checksum) { o.desync = true; paused = true; return; }
			event.number = tick; event.stateID = id; event.hash = hash; event.state = std::move(o.assembling); o.assemblingID = 0;
			o.queue.push_back(std::move(event));
		}
		return;
	}
	case OnlineMessage::Start:
	case OnlineMessage::CloseMap:
		break;
	case OnlineMessage::Paused:
		event.flag = reader.U8() != 0;
		break;
	case OnlineMessage::Hash:
		event.number = reader.U32();
		event.hash = reader.U64();
		break;
	case OnlineMessage::Tick:
	{
		event.number = reader.U32();
		const std::uint8_t flags = reader.U8();
		event.tick.interact = (flags & 1) != 0;
		event.tick.interactHeld = (flags & 2) != 0;
		event.tick.pulse = (flags & 4) != 0;
		event.tick.lookYaw = reader.F32();
		event.tick.lookPitch = reader.F32();
		const std::uint8_t count = reader.U8();
		for (std::uint8_t index = 0; index < count; ++index) { event.tick.feet.push_back(reader.U8()); }
		++o.queuedTicks;
		break;
	}
	default:
		return;
	}
	if (!reader.Ok())
	{
		Log::Write(LogLevel::Error, "BabyDollNet", "Malformed message from host");
		if (type == OnlineMessage::Tick) { --o.queuedTicks; }
		return;
	}
	o.queue.push_back(std::move(event));
}

void BabyDollApplication::ApplyOnlineEvent(const OnlineEvent& event)
{
	BabyDollOnline& o = *online;
	switch (event.type)
	{
	case OnlineMessage::StateChunk:
	{
		if (!v4 || event.stateID <= o.receivedStateID) { return; }
		NetReader frame(event.state); const std::uint32_t count = frame.U32();
		if (count > V4StateLimit || count + 5 > event.state.size()) { o.desync = true; paused = true; return; }
		std::vector<std::uint8_t> core(count); for (std::uint8_t& value : core) { value = frame.U8(); }
		const std::uint8_t audioCount = frame.U8(); bool valid = audioCount <= 64;
		std::vector<ObjectAudioEvent> events;
		for (std::uint8_t i = 0; i < audioCount && valid; ++i)
		{
			ObjectAudioEvent sound; sound.sfxID = ReadLongText(frame, valid); sound.position = ReadVector(frame); sound.volumeScale = frame.F32(); sound.wav = ReadLongText(frame, valid);
			if (sound.sfxID.size() > 128 || !std::isfinite(sound.position.Length()) || !std::isfinite(sound.volumeScale) || sound.volumeScale < 0 || sound.volumeScale > 10
				|| (!sound.wav.empty() && (!sound.wav.starts_with("Game/Content/") || !sound.wav.ends_with(".wav") || sound.wav.find("..") != std::string::npos))) { valid = false; }
			events.push_back(std::move(sound));
		}
		if (!valid || !frame.Ok() || !frame.AtEnd() || !ApplyV4OnlineState(core, event.hash))
		{
			o.desync = true; o.desyncTick = event.number; paused = true; o.status = "Invalid or mismatched V4 snapshot";
			Log::Write(LogLevel::Error, "BabyDollNet", o.status);
			NetWriter error; error.U8(static_cast<std::uint8_t>(OnlineMessage::Desync)); error.U32(event.number); o.net.Send(error.bytes); return;
		}
		o.receivedStateID = event.stateID; o.tick = event.number; ++o.hashChecks;
		ObserveV4OnlineState();
		for (const ObjectAudioEvent& sound : events) { audio.Play(sound.sfxID, sound.position, sound.volumeScale, sound.wav); }
		NetWriter ack; ack.U8(static_cast<std::uint8_t>(OnlineMessage::StateAck)); ack.U32(event.stateID); ack.U64(HashBytes(CaptureV4OnlineCore())); o.net.Send(ack.bytes);
		return;
	}
	case OnlineMessage::Start:
		StartOnlineRun();
		return;
	case OnlineMessage::Paused:
		paused = event.flag;
		if (paused) { SetCaptured(false); }
		else { SetOnlineCaptured(true); }
		return;
	case OnlineMessage::CloseMap:
		evacuationMapOpen = false;
		paused = false;
		SetOnlineCaptured(true);
		return;
	case OnlineMessage::Hash:
	{
		++o.hashChecks;
		const std::uint64_t local = OnlineStateHash();
		if ((event.number != o.tick || event.hash != local) && !o.desync)
		{
			o.desync = true;
			o.desyncTick = event.number;
			Log::Write(LogLevel::Error, "BabyDollNet", "Desync at tick " + std::to_string(event.number) + " (local tick " + std::to_string(o.tick) + ")");
			NetWriter writer;
			writer.U8(static_cast<std::uint8_t>(OnlineMessage::Desync));
			writer.U32(event.number);
			o.net.Send(writer.bytes);
		}
		return;
	}
	default:
		return;
	}
}

void BabyDollApplication::UpdateOnline(const PrototypeInputFrame& frame, float elapsed)
{
	BabyDollOnline& o = *online;
	o.now = NowSeconds();
	o.net.Update(o.now);
	if (o.net.TakeConnected())
	{
		++o.connections;
		if (OnlineGuest())
		{
			NetWriter writer;
			writer.U8(static_cast<std::uint8_t>(OnlineMessage::Hello));
			writer.U32(BabyDollNetConfig::ProtocolVersion);
			writer.Str(o.fingerprint);
			o.net.Send(writer.bytes);
			o.status = "Connected to " + o.net.GetPeerAddress() + ". Checking game version...";
		}
		else { o.status = "Partner connected: " + o.net.GetPeerAddress() + ". Checking game version..."; }
	}
	if (o.net.TakeDisconnected())
	{
		o.peerReady = false;
		o.status = "Partner disconnected.";
		if (OnlineGuest())
		{
			o.queue.clear();
			o.assembling.clear(); o.assemblingID = 0;
			o.queuedTicks = 0;
			o.started = false;
		}
		if (!paused) { paused = true; SetCaptured(false); }
		if (OnlineAutoTest() && !(v4 && o.launch.v4Scenario)) { FinishOnlineAutoTest("partner disconnected"); }
	}
	for (const auto& message : o.net.TakeMessages())
	{
		HandleOnlineMessage(message);
		if (!online) { return; }
	}
	if (v4 && OnlineAutoTest() && OnlineGuest() && !o.net.IsConnected() && !o.net.IsConnecting() && o.now > o.retryAt) { o.net.Connect(o.launch.address); o.retryAt = o.now + .5; }
	if (frame.toggleDiagnostics) { showDebug = !showDebug; }
	if (v4 && OnlineAutoTest() && !OnlineGuest() && o.started && o.launch.v4Scenario) { RunV4OnlineScenario(); }

	if (OnlineGuest()) { UpdateOnlineGuest(frame, elapsed); }
	else { UpdateOnlineHost(frame, elapsed); }

	if (OnlineAutoTest())
	{
		if (o.launch.expectReject && !OnlineGuest() && o.rejections > 0 && o.now >= o.retryAt) { FinishOnlineAutoTest("expected mismatched map rejected"); }
		if (!OnlineGuest() && !o.started && o.peerReady) { StartOnlineRun(); }
		const double limit = o.launch.autoTestSeconds + (OnlineGuest() ? 2.0 : 0.0);
		const double origin = v4 ? o.autoStartedAt : o.startedAt;
		if (origin >= 0 && o.now - origin > limit)
		{
			if (v4 && !OnlineGuest() && !o.launch.expectReject)
			{
				if (!o.autoFinishing) { o.autoFinishing = true; paused = true; SendV4OnlineState(); o.finalStateID = o.stateID; o.finalWaitUntil = o.now + 1; }
				if (!o.sentStates.contains(o.finalStateID) || o.now >= o.finalWaitUntil) { FinishOnlineAutoTest("final state acknowledged"); }
			}
			else { FinishOnlineAutoTest("time limit"); }
		}
		if (v4 && origin < 0 && o.now - o.createdAt > 15) { FinishOnlineAutoTest("connection timeout"); }
	}
}

void BabyDollApplication::UpdateOnlineHost(const PrototypeInputFrame& frame, float elapsed)
{
	BabyDollOnline& o = *online;
	const bool toggle = frame.togglePause || o.pauseRequested;
	o.pauseRequested = false;
	if (evacuationMapOpen && (toggle || frame.command.interact))
	{
		evacuationMapOpen = false;
		paused = false;
		SetOnlineCaptured(true);
		o.net.Send(Message(OnlineMessage::CloseMap));
		o.sentPaused = false;
	}
	else if (toggle && o.started && progress.stage != EscapeStage::Cleared)
	{
		if (!paused) { paused = true; SetCaptured(false); }
		else if (!inspect && o.peerReady) { paused = false; SetOnlineCaptured(true); }
	}

	const bool live = o.started && o.peerReady && !paused && !inspect && (OnlineAutoTest() || (captured && !justCaptured) || (v4 && evacuationMapOpen && !v4MapViewPause));
	if (live)
	{
		// 호스트는 P1이다. 왼발(S)과 상호작용(T), Space만 쓴다. 오른발은 참가자 입력으로 들어온다.
		for (int foot : frame.command.feet)
		{
			if (foot == 0) { pending.feet.push_back(0); }
		}
		if (OnlineAutoTest() && o.now >= o.nextBotFoot)
		{
			pending.feet.push_back(0);
			o.nextBotFoot = o.now + 0.44;
		}
		pending.interactHeld = frame.command.interactHeld || (v4 && o.launch.v4Scenario && (o.scenarioStage == 7 || o.scenarioStage == 19));
		pending.interact = pending.interact || frame.command.interact;
		pending.pulse = pending.pulse || frame.command.pulse;
		accumulator += elapsed;
		while (accumulator >= FixedStep)
		{
			OnlineTick tick;
			tick.feet = pending.feet;
			tick.interact = pending.interact;
			tick.interactHeld = pending.interactHeld;
			tick.pulse = pending.pulse;
			tick.lookYaw = o.lookYaw;
			tick.lookPitch = o.lookPitch;
			o.lookYaw = o.lookPitch = 0.0f;
			NetWriter writer;
			if (!v4) { WriteTick(writer, o.tick, tick); o.net.Send(writer.bytes); }
			RunOnlineTick(tick);
			if (!v4 && o.tick % HashInterval == 0)
			{
				NetWriter hash;
				hash.U8(static_cast<std::uint8_t>(OnlineMessage::Hash));
				hash.U32(o.tick);
				hash.U64(OnlineStateHash());
				o.net.Send(hash.bytes);
				++o.hashChecks;
			}
			if (evacuationMapOpen && (!v4 || v4MapViewPause)) { accumulator = 0.0f; break; }
			if (!physicsHealthy) { paused = true; SetCaptured(false); }
			pending.feet.clear();
			pending.interact = pending.pulse = false;
			accumulator -= FixedStep;
			if (paused) { accumulator = 0.0f; break; }
		}
	}
	else
	{
		pending = {};
		accumulator = 0.0f;
		o.lookYaw = o.lookPitch = 0.0f;
	}
	if (v4 && !o.autoFinishing && o.started && o.peerReady && o.now >= o.nextStateAt) { SendV4OnlineState(); }
	if (o.started && paused != o.sentPaused)
	{
		NetWriter writer;
		writer.U8(static_cast<std::uint8_t>(OnlineMessage::Paused));
		writer.U8(paused ? 1 : 0);
		o.net.Send(writer.bytes);
		o.sentPaused = paused;
	}
}

void BabyDollApplication::UpdateOnlineGuest(const PrototypeInputFrame& frame, float elapsed)
{
	BabyDollOnline& o = *online;
	// 참가자는 P2다. 오른발(S 또는 마침표)과 마우스 시야를 호스트로 보낸다. Esc는 호스트에 일시정지를 요청한다.
	leftFootDown = false;
	rightFootDown = frame.leftDown || frame.rightDown;
	if (frame.togglePause && o.started) { o.net.Send(Message(OnlineMessage::PauseRequest)); }
	const bool canInput = o.started && o.peerReady && !paused && (OnlineAutoTest() || (captured && !justCaptured));
	if (canInput)
	{
		int feet = static_cast<int>(frame.command.feet.size());
		float yaw = frame.command.mouseX * config.mouseSensitivity;
		float pitch = frame.command.mouseY * config.mouseSensitivity;
		if (OnlineAutoTest())
		{
			if (o.now >= o.nextBotFoot) { ++feet; o.nextBotFoot = o.now + 0.44; }
			yaw += static_cast<float>(std::sin(o.now * 0.9) * 0.6);
			pitch += static_cast<float>(std::sin(o.now * 0.4) * 0.15);
		}
		if (feet > 0 || yaw != 0.0f || pitch != 0.0f)
		{
			NetWriter writer;
			writer.U8(static_cast<std::uint8_t>(OnlineMessage::Input));
			writer.U8(static_cast<std::uint8_t>((std::min)(feet, 255)));
			writer.F32(yaw);
			writer.F32(pitch);
			o.net.Send(writer.bytes);
		}
	}

	// 받은 순서대로 실행한다. 틱은 화면 시간에 맞춰 소비하고, 밀리면 따라잡는다.
	if (o.started) { accumulator += elapsed; }
	while (!o.queue.empty() && online)
	{
		const OnlineEvent& event = o.queue.front();
		if (event.type == OnlineMessage::Tick)
		{
			if (accumulator < FixedStep && o.queuedTicks <= GuestCatchUpTicks) { break; }
			const OnlineTick tick = event.tick;
			o.queue.pop_front();
			--o.queuedTicks;
			RunOnlineTick(tick);
			accumulator = (std::max)(0.0f, accumulator - FixedStep);
			continue;
		}
		const OnlineEvent copy = event;
		o.queue.pop_front();
		ApplyOnlineEvent(copy);
	}
	if (o.queuedTicks == 0) { accumulator = (std::min)(accumulator, FixedStep); }
	if (v4 && o.started)
	{
		BabyDollAudioFrame sound; sound.playerPosition = player->GetPosition(); sound.monsterPosition = brain->GetPosition(); sound.mode = player->GetMode(); sound.action = brain->GetAction(); sound.monsterState = brain->GetState();
		sound.bpm = heart->GetBPM(); sound.strideCm = config.dollStrideLength; sound.maxSpeed = config.maxSpeed; sound.monsterEnabled = aiEnabled; sound.hidden = player->GetMode() == PlayerMode::Hidden || traversal->IsHidden();
		sound.sameFloor = config.FloorAt(player->GetPosition().y) == config.FloorAt(brain->GetPosition().y); audio.Step(paused ? 0 : elapsed, sound);
	}
}

void BabyDollApplication::FinishOnlineAutoTest(const char* reason)
{
	BabyDollOnline& o = *online;
	if (o.autoTestDone) { return; }
	o.autoTestDone = true;
	const bool scenarioFailed = v4 && o.launch.v4Scenario && (o.scenarioCoverage != 0x3ffff || o.connections < 2);
	const bool finalUnacked = v4 && !OnlineGuest() && o.autoFinishing && o.sentStates.contains(o.finalStateID);
	const bool failed = o.launch.expectReject ? o.rejections == 0 : o.desync || o.hashChecks == 0 || scenarioFailed || finalUnacked;
	if (v4) { std::printf("V4Net coverage=%04x connections=%d snapshots=%u reject=%d\n", o.scenarioCoverage, o.connections, o.hashChecks, o.rejections); }
	char line[320];
	const Vector3 at = player->GetPosition();
	std::snprintf(line, sizeof(line), "NetTest %s: %s | ticks=%u hashChecks=%u desync=%s rtt=%.1fms | player (%.1f, %.1f, %.1f) moved %.1f cm | camera yaw %.1f | stitch state %d",
		OnlineGuest() ? "guest" : "host", reason, o.tick, o.hashChecks, o.desync ? "YES" : "no", o.net.GetRttMs(),
		at.x, at.y, at.z, PrototypeMath::Distance(at, playerStart), orbit->GetYaw(), static_cast<int>(brain->GetState()));
	Log::Write(failed ? LogLevel::Error : LogLevel::Info, "BabyDollNet", line);
	std::printf("%s\n", line);
	std::fflush(stdout);
	PostQuitMessage(failed ? 1 : 0);
}

void BabyDollApplication::DrawOnlineOverlay()
{
	if (!online) { return; }
	const BabyDollOnline& o = *online;
	const ImGuiViewport* viewport = HudViewport();
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	char text[160];
	std::snprintf(text, sizeof(text), "ONLINE %s  |  %s  |  ping %.0f ms",
		OnlineGuest() ? "P2 (right foot + look)" : "P1 HOST (left foot + T)",
		o.net.IsConnected() ? o.net.GetPeerAddress().c_str() : "no partner", o.net.GetRttMs());
	const ImVec2 size = ImGui::CalcTextSize(text);
	const ImVec2 at(viewport->WorkPos.x + viewport->WorkSize.x - size.x - 28.0f, viewport->WorkPos.y + viewport->WorkSize.y - 26.0f);
	draw->AddText(at, o.net.IsConnected() ? OnlineCyan : OnlineRed, text);
	if (o.desync)
	{
		const char* warning = "OUT OF SYNC - host should press Restart from entrance";
		const ImVec2 warningSize = ImGui::CalcTextSize(warning);
		draw->AddText(ImVec2(viewport->WorkPos.x + (viewport->WorkSize.x - warningSize.x) * 0.5f, viewport->WorkPos.y + 70.0f), OnlineRed, warning);
	}
	if (OnlineGuest() && o.started && paused && !evacuationMapOpen && progress.stage != EscapeStage::Cleared)
	{
		const char* message = "PAUSED - host or partner pressed Esc";
		const ImVec2 messageSize = ImGui::CalcTextSize(message);
		draw->AddText(ImVec2(viewport->WorkPos.x + (viewport->WorkSize.x - messageSize.x) * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.5f), IM_COL32(235, 235, 235, 255), message);
	}
}

void BabyDollApplication::DrawOnlinePanel()
{
	const ImGuiViewport* viewport = HudViewport();
	ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + 28.0f, viewport->WorkPos.y + 185.0f), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(390.0f, 0.0f), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::Begin("BabyDoll | Online co-op (LAN)", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);
	DrawOnlinePanelContents();
	ImGui::End();
}

void BabyDollApplication::DrawOnlinePanelContents()
{

	if (!online)
	{
		ImGui::TextWrapped("Two PCs on the same Wi-Fi or phone hotspot. No internet is needed.");
		ImGui::TextWrapped("Host = P1: S left foot, T interact.  Partner = P2: S or period right foot, mouse look.");
		ImGui::Separator();
		if (ImGui::Button("Host game on this PC", ImVec2(-1.0f, 36.0f))) { OpenOnline(true); }
		if (ImGui::Button("Join a host", ImVec2(-1.0f, 36.0f))) { OpenOnline(false); }
		if (ImGui::Button("Back to local play", ImVec2(-1.0f, 28.0f))) { onlineMode = false; }

		return;
	}

	BabyDollOnline& o = *online;
	ImGui::TextColored(ImVec4(0.41f, 0.86f, 0.88f, 1.0f), "%s", OnlineGuest() ? "PARTNER (P2)" : "HOST (P1)");
	ImGui::TextWrapped("%s", o.status.c_str());
	if (!o.net.GetError().empty()) { ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "%s", o.net.GetError().c_str()); }
	if (o.net.IsConnected()) { ImGui::Text("Ping %.0f ms  |  pending %zu", o.net.GetRttMs(), o.net.GetUnacked()); }
	if (o.desync) { ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.45f, 1.0f), "Out of sync at tick %u. Restart from entrance.", o.desyncTick); }
	ImGui::Separator();

	if (progress.stage == EscapeStage::Cleared && o.started)
	{
		ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.7f, 1.0f), "YOU ESCAPED");
		ImGui::Text("Time  %02d:%02d   Caught  %d", static_cast<int>(clearTime) / 60, static_cast<int>(clearTime) % 60, deaths);
		if (!OnlineGuest() && o.peerReady && ImGui::Button("Play again", ImVec2(-1.0f, 34.0f))) { StartOnlineRun(); }
	}
	else if (!OnlineGuest())
	{
		ImGui::TextUnformatted("Tell your partner one of these addresses:");
		for (const std::string& address : o.localAddresses) { ImGui::BulletText("%s", address.c_str()); }
		ImGui::TextDisabled("UDP port %u. Allow the firewall prompt (also Public networks).", o.net.GetPort());
		ImGui::BeginDisabled(!o.peerReady);
		if (!o.started)
		{
			if (ImGui::Button("Begin escape (both PCs)", ImVec2(-1.0f, 36.0f))) { StartOnlineRun(); }
		}
		else
		{
			if (paused && !evacuationMapOpen && ImGui::Button("Continue", ImVec2(-1.0f, 36.0f))) { paused = false; SetOnlineCaptured(true); }
			if (ImGui::Button("Restart from entrance", ImVec2(-1.0f, 28.0f))) { StartOnlineRun(); }
		}
		ImGui::EndDisabled();
	}
	else
	{
		if (!o.net.IsConnected() && !o.net.IsConnecting())
		{
			ImGui::TextUnformatted("Hosts found on this network:");
			if (o.net.GetHosts().empty()) { ImGui::TextDisabled("  searching..."); }
			for (const NetHostInfo& host : o.net.GetHosts())
			{
				const std::string label = host.name + "  (" + host.address + ")";
				if (ImGui::Button(label.c_str(), ImVec2(-1.0f, 30.0f))) { o.net.Connect(host.address); o.status = "Connecting to " + host.address + "..."; }
			}
			ImGui::TextUnformatted("Or type the host address:");
			ImGui::SetNextItemWidth(200.0f);
			ImGui::InputText("##hostAddress", o.joinAddress, sizeof(o.joinAddress));
			ImGui::SameLine();
			if (ImGui::Button("Join", ImVec2(-1.0f, 0.0f)) && o.net.Connect(o.joinAddress)) { o.status = std::string("Connecting to ") + o.joinAddress + "..."; }
		}
		else if (o.net.IsConnecting())
		{
			ImGui::Text("Connecting to %s ...", o.net.GetPeerAddress().c_str());
		}
		else if (o.started)
		{
			if (paused && !evacuationMapOpen && ImGui::Button("Ask host to continue", ImVec2(-1.0f, 34.0f))) { o.net.Send(Message(OnlineMessage::PauseRequest)); }
			if (!paused && !captured && ImGui::Button("Control the camera (capture mouse)", ImVec2(-1.0f, 34.0f))) { SetCaptured(true); }
		}
	}
	ImGui::Separator();
	if (ImGui::CollapsingHeader("Controls guide"))
	{
		ImGui::TextWrapped(v4 ? "Host (P1): S = left foot, T = use / hold to hide / put down, Esc = pause." : "Host (P1): S = left foot, T = interact (hold to hide or hang), Space = loud distraction, Esc = pause.");
		ImGui::TextWrapped("Partner (P2): S or period = right foot, mouse = look, Esc = pause request.");
		ImGui::TextWrapped("Alternate feet with your partner to walk. Both screens show the same body.");
	}
	if (ImGui::CollapsingHeader("Settings / Quit"))
	{
		if (v4) { ImGui::BeginDisabled(OnlineGuest()); DrawV4Settings(); ImGui::EndDisabled(); }
		ImGui::SliderFloat("Mouse sensitivity", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
		if (!nativeMap && ImGui::Button("Quit game")) { PostQuitMessage(0); }
	}
	if (ImGui::Button("Leave online session", ImVec2(-1.0f, 28.0f))) { LeaveOnline(); }

}

void BabyDollApplication::ApplyConfiguredOnlineLaunch()
{
	if (!onlineLaunch || online || contentScene->editing || (contentScene->testing && !nativeMap)) { return; }
	const BabyDollOnlineLaunch launch = *onlineLaunch;
	if (OpenOnline(launch.host) && launch.join) { online->net.Connect(launch.address); }
	onlineLaunch.reset();
}

void BabyDollApplication::PlayReplicatedCue(const std::string& cue, const Vector3& position, float volume, const std::string& wav)
{
	audio.Play(cue, position, volume, wav);
	if (v4 && online && !OnlineGuest() && online->audioEvents.size() < 64) { online->audioEvents.push_back({cue, position, volume, wav}); }
}

std::vector<std::uint8_t> BabyDollApplication::CaptureV4OnlineCore() const
{
	PrototypeCheckpoint live;
	live.tables.clear();
	live.playerPosition = player->GetPosition(); live.facingYaw = player->GetYaw(); live.playerLastFoot = player->GetLastFoot();
	live.monsterPosition = brain->GetPosition(); live.monster = brain->Capture(); live.heart = heart->Capture();
	live.progress = progress; live.hands = inventory->Capture(); live.door = exitDoor ? exitDoor->state : DoorState{};
	live.soundSequence = hearing->GetSequence(); live.contentRevision = online->fingerprint; live.v4State = CaptureV4State();
	for (const HideTableComponent* table : tables) { live.tables.push_back(table->Capture()); }
	live.props = physicsProps.Capture(*world); live.gameplay = CaptureContentGameplay();
	NetWriter writer; writer.U32(4);
	WriteLongText(writer, EncodePrototypeCheckpoint(live)); WriteLongText(writer, EncodePrototypeCheckpoint(checkpoint));
	writer.U8(static_cast<std::uint8_t>(player->GetMode())); writer.F32(player->GetSpeed()); writer.U8(player->IsStumbling() ? 1 : 0);
	writer.Put<std::int32_t>(occupiedTable);
	for (float value : {gameTime, clearTime, caughtTime, exitTime, playerActionRemaining, soundRadius, footRadius, soundPulseTime, footErrorTime[0], footErrorTime[1], orbit->GetYaw(), orbit->GetPitch()}) { writer.F32(value); }
	writer.Put<std::int32_t>(deaths); writer.Put<std::int32_t>(v4->assistMode); writer.Put<std::int32_t>(v4->ignoredMistakes);
	for (float value : {v4->assistDeathCount, v4->assistIgnoreCount, v4->assistWrongSoundScale}) { writer.F32(value); }
	for (bool value : {paused, evacuationMapOpen, v4MapViewPause, v4->assistEnabled, v4->assistAuto, v4->knocking, aiEnabled, lightsEnabled}) { writer.U8(value ? 1 : 0); }
	const TraversalNetState route = traversal->CaptureNetwork();
	for (int value : {route.active, route.lastFoot, route.mistakeFoot, route.slips, route.floor}) { writer.Put<std::int32_t>(value); }
	for (float value : {route.progress, route.targetProgress, route.stamina, route.sinceFoot, route.speed, route.stumbleTime}) { writer.F32(value); }
	writer.U8(route.reverse ? 1 : 0); writer.U8(route.mistake ? 1 : 0);
	WriteTransform(writer, camera->GetGameObject()->GetComponent<TransformComponent>()->GetTransform()); writer.F32(camera->GetVerticalFovDegrees());
	writer.U16(static_cast<std::uint16_t>(lamps.size()));
	for (const ProximityLightComponent* lamp : lamps)
	{
		const ProximityLightNetState state = lamp->CaptureNetwork(); writer.F32(state.elapsed); writer.F32(state.intensity); writer.U8(state.dark ? 1 : 0);
	}
	return writer.bytes;
}

bool BabyDollApplication::ApplyV4OnlineState(const std::vector<std::uint8_t>& bytes, std::uint64_t expectedHash)
{
	NetReader reader(bytes); bool valid = reader.U32() == 4;
	PrototypeCheckpoint live, saved;
	const std::string liveText = ReadLongText(reader, valid), savedText = ReadLongText(reader, valid);
	if (!valid || !DecodePrototypeCheckpoint(liveText, live) || !DecodePrototypeCheckpoint(savedText, saved) || !ValidV4State(live) || !ValidV4State(saved)) { return false; }
	if (live.contentRevision != online->fingerprint || live.tables.size() != tables.size() || live.props.size() != physicsProps.GetCount() || live.gameplay.size() != contentScene->gameplay.size()) { return false; }
	if (saved.tables.size() != tables.size() || saved.props.size() != physicsProps.GetCount() || saved.gameplay.size() != contentScene->gameplay.size()) { return false; }
	for (std::size_t i = 0; i < live.gameplay.size(); ++i) { if (live.gameplay[i].id != contentScene->gameplay[i].item.id || saved.gameplay[i].id != contentScene->gameplay[i].item.id) { return false; } }
	const std::uint8_t mode = reader.U8(); const float speed = reader.F32(); const bool stumbling = reader.U8() != 0;
	const int table = reader.Get<std::int32_t>();
	float values[12]{}; for (float& value : values) { value = reader.F32(); if (!std::isfinite(value) || std::abs(value) > 10000000) { valid = false; } }
	const int dead = reader.Get<std::int32_t>(), assist = reader.Get<std::int32_t>(), ignored = reader.Get<std::int32_t>();
	float tuning[3]{}; for (float& value : tuning) { value = reader.F32(); if (!std::isfinite(value)) { valid = false; } }
	bool flags[8]{}; for (bool& value : flags) { const std::uint8_t flag = reader.U8(); if (flag > 1) { valid = false; } value = flag != 0; }
	TraversalNetState route; int* ints[]{&route.active, &route.lastFoot, &route.mistakeFoot, &route.slips, &route.floor};
	for (int* value : ints) { *value = reader.Get<std::int32_t>(); }
	float* floats[]{&route.progress, &route.targetProgress, &route.stamina, &route.sinceFoot, &route.speed, &route.stumbleTime};
	for (float* value : floats) { *value = reader.F32(); if (!std::isfinite(*value) || std::abs(*value) > 1000000) { valid = false; } }
	route.reverse = reader.U8() != 0; route.mistake = reader.U8() != 0;
	const Transform pose = ReadTransform(reader); const float fov = reader.F32();
	const std::uint16_t lampCount = reader.U16();
	if (lampCount != lamps.size() || lampCount > 256) { return false; }
	std::vector<ProximityLightNetState> lightStates(lampCount);
	for (ProximityLightNetState& light : lightStates)
	{
		light.elapsed = reader.F32(); light.intensity = reader.F32(); const std::uint8_t dark = reader.U8(); light.dark = dark != 0;
		if (!std::isfinite(light.elapsed) || light.elapsed < 0 || light.elapsed > 1000000 || !std::isfinite(light.intensity) || light.intensity < 0 || light.intensity > 100 || dark > 1) { valid = false; }
	}
	const float quaternion = pose.rotation.x * pose.rotation.x + pose.rotation.y * pose.rotation.y + pose.rotation.z * pose.rotation.z + pose.rotation.w * pose.rotation.w;
	if (!valid || !reader.Ok() || !reader.AtEnd() || mode > static_cast<int>(PlayerMode::Hanging) || !std::isfinite(speed) || speed < 0 || speed > 5000 || table < -1 || table >= static_cast<int>(tables.size())
		|| assist < 1 || assist > 3 || dead < 0 || ignored < 0 || tuning[0] < 1 || tuning[1] < 1 || tuning[2] < 0 || tuning[2] > 1
		|| route.active < -1 || route.active >= static_cast<int>(traversal->links.size()) || route.lastFoot < -1 || route.lastFoot > 1 || route.mistakeFoot < -1 || route.mistakeFoot > 1 || route.floor < 0 || route.floor > 1 || route.slips < 0 || route.progress < 0 || route.progress > 1 || route.targetProgress < 0 || route.targetProgress > 1 || route.stamina < 0 || route.speed < 0 || !std::isfinite(quaternion) || std::abs(quaternion - 1) > .001f || !std::isfinite(fov) || fov < 1 || fov > 179
		|| !std::isfinite(pose.position.Length()) || !std::isfinite(pose.scale.Length()) || pose.position.Length() > 100000 || (pose.scale - Vector3{1, 1, 1}).Length() > .01f) { return false; }
	// Complete validation precedes any world mutation.
	progress = live.progress; inventory->Restore(live.hands); if (exitDoor) { exitDoor->Restore(live.door); }
	RestoreContentGameplay(live.gameplay);
	for (std::size_t i = 0; i < tables.size(); ++i) { tables[i]->Restore(live.tables[i]); }
	physicsProps.Restore(*world, live.props); physicsProps.SyncSpace(*world, space);
	if (doll && (live.playerPosition - player->GetPosition()).Length() > 500) { doll->Reset(live.playerPosition); }
	if (doll && values[4] > playerActionRemaining + .02f) { doll->UseHand(1); }
	player->ApplyRemote(live.playerPosition, live.facingYaw, static_cast<PlayerMode>(mode), speed, live.playerLastFoot, stumbling);
	heart->Restore(live.heart); hearing->RestoreSequence(live.soundSequence);
	deaths = dead; v4->ignoredMistakes = ignored;
	checkpoint = live; RestoreV4Checkpoint(); checkpoint = std::move(saved);
	occupiedTable = table; traversal->ApplyNetwork(route);
	for (std::size_t i = 0; i < lightStates.size(); ++i) { lamps[i]->ApplyNetwork(lightStates[i]); }
	gameTime = values[0]; clearTime = values[1]; caughtTime = values[2]; exitTime = values[3]; playerActionRemaining = values[4];
	soundRadius = values[5]; footRadius = values[6]; soundPulseTime = values[7]; footErrorTime = {values[8], values[9]}; orbit->ApplyRemoteLook(values[10], values[11]);
	v4->assistMode = assist; v4->assistDeathCount = tuning[0]; v4->assistIgnoreCount = tuning[1]; v4->assistWrongSoundScale = tuning[2];
	const bool wasReading = evacuationMapOpen;
	paused = flags[0]; evacuationMapOpen = flags[1]; v4MapViewPause = flags[2]; v4->assistEnabled = flags[3]; v4->assistAuto = flags[4]; v4->knocking = flags[5]; aiEnabled = flags[6]; lightsEnabled = flags[7];
	previousPlayerPosition = player->GetPosition(); previousPlayerYaw = player->GetYaw(); previousMonsterPosition = brain->GetPosition(); previousMonsterYaw = brain->GetYaw();
	ApplyTableVisuals(); ApplyProgressVisuals();
	online->remoteCamera = pose; online->remoteFov = fov; online->hasRemoteCamera = true;
	camera->GetGameObject()->GetComponent<TransformComponent>()->SetTransform(pose); camera->SetVerticalFovDegrees(fov);
	if (paused || evacuationMapOpen) { SetCaptured(false); }
	else if (wasReading) { SetOnlineCaptured(true); }
	const std::uint64_t actual = HashBytes(CaptureV4OnlineCore());
	if (actual != expectedHash) { Log::Write(LogLevel::Error, "BabyDollNet", "V4 applied state hash differs: expected " + std::to_string(expectedHash) + " got " + std::to_string(actual)); return false; }
	return true;
}

void BabyDollApplication::SendV4OnlineState()
{
	BabyDollOnline& o = *online;
	if (!o.peerReady || !o.started || o.net.GetUnacked() > 128) { return; }
	NetWriter payload; const std::vector<std::uint8_t> core = CaptureV4OnlineCore();
	ObserveV4OnlineState();
	const std::uint64_t hash = HashBytes(core);
	payload.U32(static_cast<std::uint32_t>(core.size())); payload.bytes.insert(payload.bytes.end(), core.begin(), core.end());
	payload.U8(static_cast<std::uint8_t>(o.audioEvents.size()));
	for (const ObjectAudioEvent& event : o.audioEvents)
	{
		WriteLongText(payload, event.sfxID); WriteVector(payload, event.position); payload.F32(event.volumeScale); WriteLongText(payload, event.wav);
	}
	o.audioEvents.clear();
	if (payload.bytes.size() > V4StateLimit) { o.desync = true; paused = true; return; }
	const std::uint32_t id = ++o.stateID;
	if (id == 1) { Log::Write(LogLevel::Info, "BabyDollNet", "V4 authoritative snapshots: " + std::to_string(payload.bytes.size()) + " bytes, 20 Hz, bounded reliable fragments"); }
	const std::uint64_t checksum = HashBytes(payload.bytes);
	const std::size_t count = (payload.bytes.size() + V4FragmentSize - 1) / V4FragmentSize;
	for (std::size_t index = 0; index < count; ++index)
	{
		NetWriter chunk; chunk.U8(static_cast<std::uint8_t>(OnlineMessage::StateChunk)); chunk.U32(id); chunk.U32(o.tick);
		chunk.U16(static_cast<std::uint16_t>(index)); chunk.U16(static_cast<std::uint16_t>(count)); chunk.U32(static_cast<std::uint32_t>(payload.bytes.size())); chunk.U64(hash); chunk.U64(checksum);
		const std::size_t start = index * V4FragmentSize, finish = (std::min)(start + V4FragmentSize, payload.bytes.size());
		chunk.bytes.insert(chunk.bytes.end(), payload.bytes.begin() + start, payload.bytes.begin() + finish); o.net.Send(chunk.bytes);
	}
	o.sentStates[id] = hash;
	while (o.sentStates.size() > 128) { o.sentStates.erase(o.sentStates.begin()); }
	o.nextStateAt = o.now + .05;
}

void BabyDollApplication::ObserveV4OnlineState()
{
	if (!v4 || !online || !online->launch.v4Scenario) { return; }
	std::uint32_t& mask = online->scenarioCoverage;
	mask |= 1;
	if (inventory->Contains(1)) { mask |= 1u << 1; }
	for (const ContentGameplayBinding& binding : contentScene->gameplay)
	{
		if (binding.item.behavior == ContentBehavior::Key && binding.item.keyID == 1 && !binding.acquired && std::abs(binding.item.transform.position.x - 100) < 1) { mask |= 1u << 2; }
		if (binding.item.behavior == ContentBehavior::Lure && binding.lureRemaining > 0) { mask |= 1u << 3; }
		if (binding.item.behavior == ContentBehavior::Lure && binding.destroyed) { mask |= 1u << 9; }
	}
	if (evacuationMapOpen && paused) { mask |= 1u << 4; }
	if (v4->assistEnabled && v4->assistMode == 3 && v4->assistWrongSoundScale == .2f) { mask |= 1u << 5; }
	if (v4->knocking) { mask |= 1u << 6; }
	if (tables[0]->IsBroken()) { mask |= 1u << 7; }
	if (v4->shutterClosed && !v4->monsters[1] && v4->activeFloor == 0) { mask |= 1u << 8; }
	if (player->GetMode() == PlayerMode::Caught) { mask |= 1u << 10; }
	if ((mask & (1u << 10)) && player->GetMode() == PlayerMode::Moving && deaths >= 6) { mask |= 1u << 11; }
	if ((mask & (1u << 8)) && !v4->shutterClosed && v4->monsters[1]) { mask |= 1u << 12; }
	if (online->connections >= 2) { mask |= 1u << 13; }
	if (evacuationMapOpen && !paused && !v4MapViewPause) { mask |= 1u << 14; }
	if (paused && player->GetMode() == PlayerMode::Caught) { mask |= 1u << 15; }
	if (traversal->IsActive() && player->GetMode() == PlayerMode::Crawling && traversal->GetSpeed() > 0) { mask |= 1u << 16; }
	if (player->GetMode() == PlayerMode::Hidden && occupiedTable >= 0) { mask |= 1u << 17; }
}

void BabyDollApplication::RunV4OnlineScenario()
{
	BabyDollOnline& o = *online;
	const int stage = static_cast<int>(o.now - o.autoStartedAt);
	if (stage <= o.scenarioStage || stage > 20) { return; }
	o.scenarioStage = stage;
	ContentGameplayBinding* key = nullptr; ContentGameplayBinding* lure = nullptr;
	for (ContentGameplayBinding& binding : contentScene->gameplay)
	{
		if (binding.item.behavior == ContentBehavior::Key && binding.item.keyID == 1) { key = &binding; }
		if (binding.item.behavior == ContentBehavior::Lure) { lure = &binding; }
	}
	if (!key || !lure) { o.desync = true; return; }
	switch (stage)
	{
	case 1:
		aiEnabled = false; godMode = true; inventory->Consume(); inventory->Take(key->item.keyID, 1); key->acquired = true; StepContentGameplay(0); break;
	case 2:
		DropV4Item({100, 0, -1200}, false); break;
	case 3:
		inventory->Take(lure->item.keyID, 1); lure->acquired = true; DropV4Item({300, 0, -1200}, true); break;
	case 4:
		evacuationMapOpen = paused = true; break;
	case 5:
		evacuationMapOpen = paused = false; deaths = 5; v4->assistEnabled = true; v4->assistMode = 3; v4->assistWrongSoundScale = .2f; break;
	case 6:
		brain->Reset(layout.doorPosition + Vector3{-170, 0, 0}); brain->ChangeState(StitchState::Chase); aiEnabled = true; exitDoor->Restore({true, false, 0}); break;
	case 7:
		aiEnabled = false; TeleportForTest(tables[0]->center + Vector3{0, 0, -230}); Interact(0); break;
	case 8:
		tables[0]->Break(); ApplyTableVisuals(); LeaveTable(true); break;
	case 9:
		TeleportForTest({1500, -v4->basementDepth, -1150}); StepV4(.01f); break;
	case 10:
		lure->acquired = true; lure->destroyed = false; lure->lurePosition = brain->GetPosition() + Vector3{50, 0, 0}; lure->lureRemaining = 5;
		aiEnabled = true; StepV4(.01f); aiEnabled = false; break;
	case 11:
		godMode = false; BeginCaught(); break;
	case 14:
		ResetRun(false); paused = false; inspect = false; break;
	case 15:
		v4MapViewPause = false; evacuationMapOpen = true; paused = false; break;
	case 16:
		o.net.Close(); o.net.StartHost(); o.peerReady = o.started = false; paused = true; break;
	case 17:
		aiEnabled = false; evacuationMapOpen = paused = false; TeleportForTest(traversal->links[0].start); traversal->Begin(0, *player, config, &space); break;
	case 19:
		TeleportForTest(tables[0]->center + Vector3{0, 0, -230}); Interact(0); break;
	case 20:
		LeaveTable(false); break;
	default:
		break;
	}
	Log::Write(LogLevel::Info, "BabyDollNet", "V4 scenario stage " + std::to_string(stage));
}
