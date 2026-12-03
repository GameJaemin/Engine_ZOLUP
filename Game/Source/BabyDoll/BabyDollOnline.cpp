#include "BabyDollOnline.h"

#include "BabyDollApplication.h"
#include "HeartComponent.h"
#include "OrbitCameraComponent.h"
#include "PlayerMoveComponent.h"
#include "StitchBrainComponent.h"
#include "TraversalComponent.h"

#include "Component/TransformComponent.h"
#include "Core/Log.h"
#include "Engine.h"
#include "Paths.h"
#include "World.h"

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
	session->fingerprint = ComputeFingerprint();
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
	grayboxReview = false;
	inspect = false;
	paused = false;
	o.started = true;
	o.tick = 0;
	o.lookYaw = o.lookPitch = 0.0f;
	o.desync = false;
	o.hashChecks = 0;
	o.startedAt = o.now;
	o.nextBotFoot = o.now + (OnlineGuest() ? 0.32 : 0.1);
	if (!OnlineGuest())
	{
		o.net.Send(Message(OnlineMessage::Start));
		o.sentPaused = false;
		o.status = "Playing with " + o.net.GetPeerAddress();
	}
	else { o.status = "Playing. Host: " + o.net.GetPeerAddress(); }
	SetOnlineCaptured(true);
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
	Simulate(command, FixedStep);
	// 로컬 경로처럼 대피도가 열린 틱에는 물리를 진행하지 않는다.
	if (!evacuationMapOpen)
	{
		if (!world->GetPhysicsScene().Update(FixedStep)) { physicsHealthy = false; }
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
			else if (fingerprint != o.fingerprint) { reason = "Different game build or content. Copy the same build folder to both PCs."; }
			if (!reason.empty())
			{
				NetWriter writer;
				writer.U8(static_cast<std::uint8_t>(OnlineMessage::Reject));
				writer.Str(reason);
				o.net.Send(writer.bytes);
				o.status = "Refused partner: " + reason;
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
		case OnlineMessage::PauseRequest:
			o.pauseRequested = true;
			return;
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
		const std::string kept = o.status;
		o.net.Close();
		o.net.StartGuest();
		o.peerReady = false;
		o.status = kept;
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
			o.queuedTicks = 0;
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
	if (frame.toggleDiagnostics) { showDebug = !showDebug; }

	if (OnlineGuest()) { UpdateOnlineGuest(frame, elapsed); }
	else { UpdateOnlineHost(frame, elapsed); }

	if (OnlineAutoTest())
	{
		if (!OnlineGuest() && !o.started && o.peerReady) { StartOnlineRun(); }
		const double limit = o.launch.autoTestSeconds + (OnlineGuest() ? 2.0 : 0.0);
		if (o.started && o.now - o.startedAt > limit) { FinishOnlineAutoTest("time limit"); }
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

	const bool live = o.started && o.peerReady && !paused && !inspect && (OnlineAutoTest() || (captured && !justCaptured));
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
			NetWriter writer;
			WriteTick(writer, o.tick, tick);
			o.net.Send(writer.bytes);
			RunOnlineTick(tick);
			if (o.tick % HashInterval == 0)
			{
				NetWriter hash;
				hash.U8(static_cast<std::uint8_t>(OnlineMessage::Hash));
				hash.U32(o.tick);
				hash.U64(OnlineStateHash());
				o.net.Send(hash.bytes);
				++o.hashChecks;
			}
			if (evacuationMapOpen) { accumulator = 0.0f; break; }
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
}

void BabyDollApplication::FinishOnlineAutoTest(const char* reason)
{
	BabyDollOnline& o = *online;
	if (o.autoTestDone) { return; }
	o.autoTestDone = true;
	const bool failed = o.desync || o.hashChecks == 0;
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
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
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
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + 28.0f, viewport->WorkPos.y + 185.0f), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(390.0f, 0.0f), ImGuiCond_Always);
	ImGui::SetNextWindowBgAlpha(0.94f);
	ImGui::Begin("BabyDoll | Online co-op (LAN)", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse);

	if (!online)
	{
		ImGui::TextWrapped("Two PCs on the same Wi-Fi or phone hotspot. No internet is needed.");
		ImGui::TextWrapped("Host = P1: S left foot, T interact.  Partner = P2: S or period right foot, mouse look.");
		ImGui::Separator();
		if (ImGui::Button("Host game on this PC", ImVec2(-1.0f, 36.0f))) { OpenOnline(true); }
		if (ImGui::Button("Join a host", ImVec2(-1.0f, 36.0f))) { OpenOnline(false); }
		if (ImGui::Button("Back to local play", ImVec2(-1.0f, 28.0f))) { onlineMode = false; }
		ImGui::End();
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
		ImGui::TextWrapped("Host (P1): S = left foot, T = interact (hold to hide or hang), Space = loud distraction, Esc = pause.");
		ImGui::TextWrapped("Partner (P2): S or period = right foot, mouse = look, Esc = pause request.");
		ImGui::TextWrapped("Alternate feet with your partner to walk. Both screens show the same body.");
	}
	if (ImGui::CollapsingHeader("Settings / Quit"))
	{
		ImGui::SliderFloat("Mouse sensitivity", &config.mouseSensitivity, 0.03f, 0.30f, "%.2f");
		if (ImGui::Button("Quit game")) { PostQuitMessage(0); }
	}
	if (ImGui::Button("Leave online session", ImVec2(-1.0f, 28.0f))) { LeaveOnline(); }
	ImGui::End();
}
