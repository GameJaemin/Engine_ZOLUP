#include "BabyDollOnline.h"

#include "BabyDollApplication.h"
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

	bool IsForeground()
	{
		DWORD process = 0;
		GetWindowThreadProcessId(GetForegroundWindow(), &process);
		return process == GetCurrentProcessId();
	}
}

namespace
{
	constexpr std::size_t StateLimit = 512 * 1024;
	constexpr std::size_t FragmentSize = 900;
	void WriteLongText(NetWriter& writer, const std::string& value)
	{
		writer.U32(static_cast<std::uint32_t>(value.size()));
		writer.bytes.insert(writer.bytes.end(), value.begin(), value.end());
	}
	std::string ReadLongText(NetReader& reader, bool& valid)
	{
		const std::uint32_t count = reader.U32();
		if (!reader.Ok() || count > StateLimit) { valid = false; return {}; }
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
	// 발전기 · 제어판 같은 미니게임 화면은 마우스를 풀지만 게임은 계속 흐른다. 그동안에도 소리를 낸다.
	const bool scenarioModal = levelScenario && !levelScenario->readID.empty();
	if (!online) { return captured || scenarioModal; }
	if (OnlineGuest()) { return online->started && !paused; }
	return captured || scenarioModal || OnlineAutoTest();
}

bool BabyDollApplication::OpenOnline(bool host)
{
	auto session = std::make_unique<BabyDollOnline>();
	if (onlineLaunch) { session->launch = *onlineLaunch; }
	session->now = NowSeconds();
	session->createdAt = session->now;
	session->fingerprint = ComputeFingerprint();
	if(levelScenario){Fnv identity;identity.Text(session->fingerprint);identity.Text("native-level-scenario-1");identity.Text(nativeNetworkIdentity);identity.Text(ContentFingerprint(contentScene->document));for(auto&[key,value]:levelScenario->tuning){identity.Text(key);identity.Value(value);}char text[32];std::snprintf(text,sizeof(text),"%016llx",static_cast<unsigned long long>(identity.value));session->fingerprint=text;}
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
	inspect = false;
	paused = false;
	o.started = true;
	o.tick = 0;
	o.lookYaw = o.lookPitch = 0.0f;
	o.desync = false;
	o.hashChecks = 0;
	o.startedAt = o.now;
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
	if (!OnlineGuest()) { SendOnlineState(); }
}

void BabyDollApplication::RunOnlineTick(const OnlineTick& tick)
{
	// 호스트가 입력을 고정 틱으로 계산하고 결과 상태를 참가자에게 전송한다.
	if (player->GetMode() != PlayerMode::Caught && !traversal->UsesFixedCamera())
	{
		if(!levelScenario||levelScenario->readID.empty())orbit->LookDegrees(tick.lookYaw, tick.lookPitch, FixedStep, config);
	}
	PrototypeCommand command;
	command.feet = tick.feet;
	command.interact = tick.interact;
	command.interactHeld = tick.interactHeld;
	command.pulse = tick.pulse;
	Simulate(command, FixedStep);
	physicsProps.SyncSpace(*world, space);
	++online->tick;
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
			else if (fingerprint != o.fingerprint) { reason = "Different game build or content. Copy the same build folder to both PCs."; }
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
			if (!reader.Ok() || !o.peerReady || !o.started || paused || inspect) { return; }
			for (std::uint8_t index = 0; index < feet; ++index) { pending.feet.push_back(1); }
			if (std::isfinite(yaw) && std::isfinite(pitch))
			{
				o.lookYaw += std::clamp(yaw, -90.0f, 90.0f);
				o.lookPitch += std::clamp(pitch, -90.0f, 90.0f);
			}
			return;
		}
		case OnlineMessage::ScenarioInput:
		{
			const float x=reader.F32(),y=reader.F32();const std::string intent=reader.Str();
			if(!levelScenario||!reader.Ok()||!reader.AtEnd()||!o.peerReady||!o.started||paused||!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1)return;
			levelScenario->cursor={x,y};
			if(intent=="color|P"&&levelScenario->mini.mode=="convpanel")levelScenario->intents.push_back(intent);
			if(intent=="close"&&!levelScenario->readID.empty())levelScenario->intents.push_back(intent);
			if(intent.starts_with("shutter|")&&levelScenario->mini.mode=="secpanel"){auto* b=ScenarioBinding(intent.substr(8));if(b&&b->item.role=="shutter")levelScenario->intents.push_back(intent);}
			return;
		}
		case OnlineMessage::PauseRequest:
			o.pauseRequested = true;
			return;
		case OnlineMessage::StateAck:
		{
			const std::uint32_t id = reader.U32(); const std::uint64_t hash = reader.U64();
			if (!reader.Ok() || !reader.AtEnd()) { return; }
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
		if (!o.peerReady || message.size() < 33) { return; }
		const std::uint32_t id = reader.U32(), tick = reader.U32();
		const std::uint16_t index = reader.U16(), count = reader.U16();
		const std::uint32_t total = reader.U32(); const std::uint64_t hash = reader.U64(), checksum = reader.U64();
		if (!reader.Ok() || total == 0 || total > StateLimit || count != (total + FragmentSize - 1) / FragmentSize || index >= count || id <= o.receivedStateID) { return; }
		const std::size_t expected = (std::min)(FragmentSize, static_cast<std::size_t>(total) - index * FragmentSize);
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
		break;
	case OnlineMessage::Paused:
		event.flag = reader.U8() != 0;
		break;
	default:
		return;
	}
	if (!reader.Ok())
	{
		Log::Write(LogLevel::Error, "BabyDollNet", "Malformed message from host");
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
		if (event.stateID <= o.receivedStateID) { return; }
		NetReader frame(event.state); const std::uint32_t count = frame.U32();
		if (count > StateLimit || count + 5 > event.state.size()) { o.desync = true; paused = true; return; }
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
		if (!valid || !frame.Ok() || !frame.AtEnd() || !ApplyScenarioOnline(core, event.hash))
		{
			o.desync = true; o.desyncTick = event.number; paused = true; o.status = "Invalid or mismatched snapshot";
			Log::Write(LogLevel::Error, "BabyDollNet", o.status);
			NetWriter error; error.U8(static_cast<std::uint8_t>(OnlineMessage::Desync)); error.U32(event.number); o.net.Send(error.bytes); return;
		}
		o.receivedStateID = event.stateID; o.tick = event.number; ++o.hashChecks;
			for (const ObjectAudioEvent& sound : events) { audio.Play(sound.sfxID, sound.position, sound.volumeScale, sound.wav); }
		NetWriter ack; ack.U8(static_cast<std::uint8_t>(OnlineMessage::StateAck)); ack.U32(event.stateID); ack.U64(HashBytes(CaptureScenarioOnline())); o.net.Send(ack.bytes);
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
			o.started = false;
		}
		if (!paused) { paused = true; SetCaptured(false); }
		if (OnlineAutoTest()) { FinishOnlineAutoTest("partner disconnected"); }
	}
	for (const auto& message : o.net.TakeMessages())
	{
		HandleOnlineMessage(message);
		if (!online) { return; }
	}
	if (frame.toggleDiagnostics) { ToggleDeveloperTools(); }

	if (OnlineGuest()) { UpdateOnlineGuest(frame, elapsed); }
	else { UpdateOnlineHost(frame, elapsed); }

	if (OnlineAutoTest())
	{
		if (o.launch.expectReject && !OnlineGuest() && o.rejections > 0 && o.now >= o.retryAt) { FinishOnlineAutoTest("expected mismatched map rejected"); }
		if (!OnlineGuest() && !o.started && o.peerReady) { StartOnlineRun(); }
		const double limit = o.launch.autoTestSeconds + (OnlineGuest() ? 2.0 : 0.0);
		const double origin = o.startedAt;
		if (origin >= 0 && o.now - origin > limit)
		{
			if (!OnlineGuest() && !o.launch.expectReject)
			{
				if (!o.autoFinishing) { o.autoFinishing = true; paused = true; SendOnlineState(); o.finalStateID = o.stateID; o.finalWaitUntil = o.now + 1; }
				if (!o.sentStates.contains(o.finalStateID) || o.now >= o.finalWaitUntil) { FinishOnlineAutoTest("final state acknowledged"); }
			}
			else { FinishOnlineAutoTest("time limit"); }
		}
		if (origin < 0 && o.now - o.createdAt > 15) { FinishOnlineAutoTest("connection timeout"); }
	}
}

void BabyDollApplication::UpdateOnlineHost(const PrototypeInputFrame& frame, float elapsed)
{
	BabyDollOnline& o = *online;
	const bool toggle = frame.togglePause || o.pauseRequested;
	o.pauseRequested = false;
	if (toggle && o.started && progress.stage != EscapeStage::Cleared)
	{
		if (!paused) { paused = true; SetCaptured(false); }
		else if (!inspect && o.peerReady) { paused = false; SetOnlineCaptured(true); }
	}

	const bool live = o.started && o.peerReady && !paused && !inspect && (OnlineAutoTest() || (captured && !justCaptured) || (levelScenario && !levelScenario->readID.empty()));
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
		pending.interactHeld = frame.command.interactHeld;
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
			RunOnlineTick(tick);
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
	if (!o.autoFinishing && o.started && o.peerReady && o.now >= o.nextStateAt) { SendOnlineState(); }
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
	const bool canInput = o.started && o.peerReady && !paused && (OnlineAutoTest() || (captured && !justCaptured) || (levelScenario && !levelScenario->readID.empty()));
	if (canInput)
	{
		int feet = static_cast<int>(frame.command.feet.size());
		float yaw = frame.command.mouseX * config.mouseSensitivity;
		float pitch = frame.command.mouseY * (config.invertMouseY ? -1.0f : 1.0f) * config.mouseSensitivity;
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

	if(levelScenario&&canInput&&!levelScenario->readID.empty()){
		std::string intent;if(!levelScenario->intents.empty()){intent=levelScenario->intents.front();levelScenario->intents.erase(levelScenario->intents.begin());}
		NetWriter writer;writer.U8(static_cast<std::uint8_t>(OnlineMessage::ScenarioInput));writer.F32(levelScenario->cursor.x);writer.F32(levelScenario->cursor.y);writer.Str(intent);o.net.Send(writer.bytes);
	}
	while (!o.queue.empty())
	{
		OnlineEvent event = std::move(o.queue.front());
		o.queue.pop_front();
		ApplyOnlineEvent(event);
	}
}

void BabyDollApplication::FinishOnlineAutoTest(const char* reason)
{
	BabyDollOnline& o = *online;
	if (o.autoTestDone) { return; }
	o.autoTestDone = true;
	const bool finalUnacked = !OnlineGuest() && o.autoFinishing && o.sentStates.contains(o.finalStateID);
	const bool failed = o.launch.expectReject ? o.rejections == 0 : o.desync || o.hashChecks == 0 || finalUnacked;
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

void BabyDollApplication::ApplyConfiguredOnlineLaunch()
{
	if (!onlineLaunch || online || !contentScene) { return; }
	const BabyDollOnlineLaunch launch = *onlineLaunch;
	if (OpenOnline(launch.host) && launch.join) { online->net.Connect(launch.address); }
	onlineLaunch.reset();
}

void BabyDollApplication::PlayReplicatedCue(const std::string& cue, const Vector3& position, float volume, const std::string& wav)
{
	audio.Play(cue, position, volume, wav);
	if (online && !OnlineGuest() && online->audioEvents.size() < 64) { online->audioEvents.push_back({cue, position, volume, wav}); }
}

void BabyDollApplication::SendOnlineState()
{
	BabyDollOnline& o = *online;
	if (!o.peerReady || !o.started || o.net.GetUnacked() > 128) { return; }
	NetWriter payload; const std::vector<std::uint8_t> core = CaptureScenarioOnline();
	const std::uint64_t hash = HashBytes(core);
	payload.U32(static_cast<std::uint32_t>(core.size())); payload.bytes.insert(payload.bytes.end(), core.begin(), core.end());
	payload.U8(static_cast<std::uint8_t>(o.audioEvents.size()));
	for (const ObjectAudioEvent& event : o.audioEvents)
	{
		WriteLongText(payload, event.sfxID); WriteVector(payload, event.position); payload.F32(event.volumeScale); WriteLongText(payload, event.wav);
	}
	o.audioEvents.clear();
	if (payload.bytes.size() > StateLimit) { o.desync = true; paused = true; return; }
	const std::uint32_t id = ++o.stateID;
	if (id == 1) { Log::Write(LogLevel::Info, "BabyDollNet", "Authoritative snapshots: " + std::to_string(payload.bytes.size()) + " bytes, 20 Hz, bounded reliable fragments"); }
	const std::uint64_t checksum = HashBytes(payload.bytes);
	const std::size_t count = (payload.bytes.size() + FragmentSize - 1) / FragmentSize;
	for (std::size_t index = 0; index < count; ++index)
	{
		NetWriter chunk; chunk.U8(static_cast<std::uint8_t>(OnlineMessage::StateChunk)); chunk.U32(id); chunk.U32(o.tick);
		chunk.U16(static_cast<std::uint16_t>(index)); chunk.U16(static_cast<std::uint16_t>(count)); chunk.U32(static_cast<std::uint32_t>(payload.bytes.size())); chunk.U64(hash); chunk.U64(checksum);
		const std::size_t start = index * FragmentSize, finish = (std::min)(start + FragmentSize, payload.bytes.size());
		chunk.bytes.insert(chunk.bytes.end(), payload.bytes.begin() + start, payload.bytes.begin() + finish); o.net.Send(chunk.bytes);
	}
	o.sentStates[id] = hash;
	while (o.sentStates.size() > 128) { o.sentStates.erase(o.sentStates.begin()); }
	o.nextStateAt = o.now + .05;
}

#include "LevelScenarioOnline.h"
