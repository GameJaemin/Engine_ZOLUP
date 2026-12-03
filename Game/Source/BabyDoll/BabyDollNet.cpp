// Winsock은 windows.h보다 먼저 포함해야 한다.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif

#include "BabyDollNet.h"

#include "Core/Log.h"

#include <random>

#pragma comment(lib, "Ws2_32.lib")

namespace
{
	constexpr std::uint32_t Magic = 0x4E444442; // "BDDN"
	enum PacketType : std::uint8_t
	{
		PacketDiscover = 1,
		PacketDiscoverReply = 2,
		PacketConnect = 3,
		PacketAccept = 4,
		PacketBusy = 5,
		PacketData = 6,
		PacketBye = 7,
	};
	// 헤더: magic(4) + type(1) + session(4) + ack(4) + count(2). 메시지마다 seq(4) + len(2).
	constexpr std::size_t DataHeader = 15;
	constexpr std::size_t MessageHeader = 6;

	int winsockUsers = 0;

	bool AcquireWinsock(std::string& error)
	{
		if (winsockUsers++ > 0) { return true; }
		WSADATA data{};
		if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
		{
			--winsockUsers;
			error = "WSAStartup failed";
			return false;
		}
		return true;
	}

	void ReleaseWinsock()
	{
		if (winsockUsers > 0 && --winsockUsers == 0) { WSACleanup(); }
	}

	std::string AddressText(std::uint32_t address)
	{
		in_addr value{};
		value.s_addr = address;
		char text[INET_ADDRSTRLEN] = {};
		inet_ntop(AF_INET, &value, text, sizeof(text));
		return text;
	}
}

BabyDollNet::BabyDollNet() = default;

BabyDollNet::~BabyDollNet()
{
	Close();
}

bool BabyDollNet::OpenSocket(std::uint16_t bindPort, bool broadcast)
{
	Close();
	if (!AcquireWinsock(error)) { return false; }
	const SOCKET handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (handle == INVALID_SOCKET)
	{
		error = "Could not create UDP socket";
		ReleaseWinsock();
		return false;
	}
	u_long nonBlocking = 1;
	ioctlsocket(handle, FIONBIO, &nonBlocking);
	// 상대가 닫힌 포트로 보낸 뒤 오는 ICMP가 recvfrom 오류로 바뀌지 않게 한다.
	BOOL reportReset = FALSE;
	DWORD returned = 0;
	WSAIoctl(handle, SIO_UDP_CONNRESET, &reportReset, sizeof(reportReset), nullptr, 0, &returned, nullptr, nullptr);
	if (broadcast)
	{
		BOOL enable = TRUE;
		setsockopt(handle, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&enable), sizeof(enable));
	}
	sockaddr_in local{};
	local.sin_family = AF_INET;
	local.sin_addr.s_addr = htonl(INADDR_ANY);
	local.sin_port = htons(bindPort);
	if (bind(handle, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR)
	{
		error = bindPort != 0 ? "Port " + std::to_string(bindPort) + " is already in use" : "Could not bind UDP socket";
		closesocket(handle);
		ReleaseWinsock();
		return false;
	}
	sockaddr_in bound{};
	int length = sizeof(bound);
	getsockname(handle, reinterpret_cast<sockaddr*>(&bound), &length);
	port = ntohs(bound.sin_port);
	socketHandle = static_cast<std::uintptr_t>(handle);
	error.clear();
	return true;
}

bool BabyDollNet::StartHost(std::uint16_t inPort)
{
	if (!OpenSocket(inPort, true)) { return false; }
	role = NetRole::Host;
	hostPort = inPort;
	Log::Write(LogLevel::Info, "BabyDollNet", "Hosting on UDP port " + std::to_string(port));
	return true;
}

bool BabyDollNet::StartGuest(std::uint16_t inHostPort)
{
	if (!OpenSocket(0, true)) { return false; }
	role = NetRole::Guest;
	hostPort = inHostPort;
	lastDiscover = -10.0;
	Log::Write(LogLevel::Info, "BabyDollNet", "Searching for hosts from UDP port " + std::to_string(port));
	return true;
}

bool BabyDollNet::Connect(const std::string& address)
{
	if (role != NetRole::Guest || !IsOpen()) { return false; }
	in_addr parsed{};
	if (inet_pton(AF_INET, address.c_str(), &parsed) != 1)
	{
		error = "Invalid IPv4 address: " + address;
		return false;
	}
	std::random_device device;
	session = device() | 1u;
	SetPeer(parsed.s_addr, hostPort);
	connected = false;
	lastConnectAttempt = -10.0;
	lastReceived = clock;
	error.clear();
	Log::Write(LogLevel::Info, "BabyDollNet", "Connecting to " + peerText);
	return true;
}

void BabyDollNet::Close()
{
	if (socketHandle != InvalidSocket)
	{
		if (connected) { SendControl(PacketBye, peerAddress, peerPort); }
		closesocket(static_cast<SOCKET>(socketHandle));
		socketHandle = InvalidSocket;
		ReleaseWinsock();
	}
	role = NetRole::None;
	hasPeer = connected = false;
	connectedEvent = disconnectedEvent = false;
	peerText.clear();
	hosts.clear();
	ResetChannel();
}

void BabyDollNet::ResetChannel()
{
	nextSend = 1;
	outgoing.clear();
	nextExpected = 1;
	early.clear();
	delivered.clear();
	ackDirty = false;
	rtt = 0.05;
}

void BabyDollNet::SetPeer(std::uint32_t address, std::uint16_t inPeerPort)
{
	ResetChannel();
	hasPeer = true;
	peerAddress = address;
	peerPort = inPeerPort;
	peerText = AddressText(address) + ":" + std::to_string(inPeerPort);
}

void BabyDollNet::Disconnect()
{
	if (connected) { disconnectedEvent = true; }
	Log::Write(LogLevel::Warning, "BabyDollNet", "Connection lost: " + peerText);
	connected = false;
	hasPeer = false;
	ResetChannel();
}

void BabyDollNet::SendRaw(const std::uint8_t* data, std::size_t size, std::uint32_t address, std::uint16_t toPort)
{
	if (socketHandle == InvalidSocket) { return; }
	sockaddr_in target{};
	target.sin_family = AF_INET;
	target.sin_addr.s_addr = address;
	target.sin_port = htons(toPort);
	sendto(static_cast<SOCKET>(socketHandle), reinterpret_cast<const char*>(data), static_cast<int>(size), 0, reinterpret_cast<const sockaddr*>(&target), sizeof(target));
	lastSent = clock;
}

void BabyDollNet::SendControl(std::uint8_t type, std::uint32_t address, std::uint16_t toPort)
{
	NetWriter writer;
	writer.U32(Magic);
	writer.U8(type);
	if (type == PacketDiscoverReply) { writer.Str(ComputerName()); }
	else { writer.U32(session); }
	SendRaw(writer.bytes.data(), writer.bytes.size(), address, toPort);
}

void BabyDollNet::Send(const std::vector<std::uint8_t>& message)
{
	if (!hasPeer || message.empty() || message.size() > BabyDollNetConfig::MaxMessage) { return; }
	Outgoing entry;
	entry.sequence = nextSend++;
	entry.data = message;
	outgoing.push_back(std::move(entry));
}

std::vector<std::vector<std::uint8_t>> BabyDollNet::TakeMessages()
{
	std::vector<std::vector<std::uint8_t>> result;
	result.swap(delivered);
	return result;
}

bool BabyDollNet::TakeConnected()
{
	const bool value = connectedEvent;
	connectedEvent = false;
	return value;
}

bool BabyDollNet::TakeDisconnected()
{
	const bool value = disconnectedEvent;
	disconnectedEvent = false;
	return value;
}

void BabyDollNet::Update(double now)
{
	clock = now;
	if (socketHandle == InvalidSocket) { return; }

	std::uint8_t buffer[2048];
	for (int guard = 0; guard < 4096; ++guard)
	{
		sockaddr_in from{};
		int fromLength = sizeof(from);
		const int received = recvfrom(static_cast<SOCKET>(socketHandle), reinterpret_cast<char*>(buffer), sizeof(buffer), 0, reinterpret_cast<sockaddr*>(&from), &fromLength);
		if (received == SOCKET_ERROR)
		{
			if (WSAGetLastError() == WSAEWOULDBLOCK) { break; }
			continue;
		}
		HandlePacket(buffer, static_cast<std::size_t>(received), from.sin_addr.s_addr, ntohs(from.sin_port), now);
	}

	if (role == NetRole::Guest)
	{
		if (!hasPeer && now - lastDiscover > 1.0)
		{
			lastDiscover = now;
			SendControl(PacketDiscover, htonl(INADDR_BROADCAST), hostPort);
			// 같은 PC에서 두 창으로 시험할 때를 위해 자기 자신에게도 묻는다.
			SendControl(PacketDiscover, htonl(INADDR_LOOPBACK), hostPort);
		}
		std::erase_if(hosts, [&](const NetHostInfo& host) { return now - host.lastSeen > 4.0; });
		if (hasPeer && !connected)
		{
			if (now - lastReceived > BabyDollNetConfig::TimeoutSeconds)
			{
				error = "No answer from " + peerText + " (check the address, Wi-Fi and firewall)";
				hasPeer = false;
				ResetChannel();
			}
			else if (now - lastConnectAttempt > 0.25)
			{
				lastConnectAttempt = now;
				SendControl(PacketConnect, peerAddress, peerPort);
			}
		}
	}

	if (connected && now - lastReceived > BabyDollNetConfig::TimeoutSeconds) { Disconnect(); }
	if (connected && outgoing.size() > 50000)
	{
		error = "Peer stopped acknowledging messages";
		Disconnect();
	}
	Flush(now);
}

void BabyDollNet::HandlePacket(const std::uint8_t* data, std::size_t size, std::uint32_t address, std::uint16_t fromPort, double now)
{
	NetReader reader(data, size);
	if (reader.U32() != Magic) { return; }
	const std::uint8_t type = reader.U8();
	if (!reader.Ok()) { return; }
	const bool fromPeer = hasPeer && address == peerAddress && fromPort == peerPort;

	switch (type)
	{
	case PacketDiscover:
		if (role == NetRole::Host) { SendControl(PacketDiscoverReply, address, fromPort); }
		return;
	case PacketDiscoverReply:
	{
		if (role != NetRole::Guest) { return; }
		const std::string name = reader.Str();
		const std::string text = AddressText(address);
		// 루프백 응답은 같은 PC 시험용이다. 실제 주소 응답과 섞이지 않게 그대로 둔다.
		auto found = std::find_if(hosts.begin(), hosts.end(), [&](const NetHostInfo& host) { return host.address == text; });
		if (found == hosts.end()) { hosts.push_back({ text, name, now }); }
		else { found->lastSeen = now; found->name = name; }
		return;
	}
	case PacketConnect:
	{
		if (role != NetRole::Host) { return; }
		const std::uint32_t requested = reader.U32();
		if (!reader.Ok()) { return; }
		const bool stale = connected && now - lastReceived > BabyDollNetConfig::TimeoutSeconds;
		if (!hasPeer || fromPeer || stale)
		{
			if (!hasPeer || !fromPeer || requested != session)
			{
				// 새 참가자이거나 같은 참가자가 다시 시작했다. 채널을 새로 연다.
				if (connected) { disconnectedEvent = true; }
				SetPeer(address, fromPort);
				session = requested;
				connected = true;
				connectedEvent = true;
				Log::Write(LogLevel::Info, "BabyDollNet", "Guest connected: " + peerText);
			}
			lastReceived = now;
			SendControl(PacketAccept, address, fromPort);
		}
		else
		{
			const std::uint32_t saved = session;
			session = requested;
			SendControl(PacketBusy, address, fromPort);
			session = saved;
		}
		return;
	}
	case PacketAccept:
		if (role == NetRole::Guest && fromPeer && reader.U32() == session && reader.Ok())
		{
			lastReceived = now;
			if (!connected)
			{
				connected = true;
				connectedEvent = true;
				Log::Write(LogLevel::Info, "BabyDollNet", "Connected to host " + peerText);
			}
		}
		return;
	case PacketBusy:
		if (role == NetRole::Guest && fromPeer && !connected)
		{
			error = "Host already has a partner";
			hasPeer = false;
			ResetChannel();
		}
		return;
	case PacketBye:
		if (fromPeer && reader.U32() == session && reader.Ok()) { Disconnect(); }
		return;
	case PacketData:
		if (fromPeer && connected)
		{
			if (reader.U32() != session || !reader.Ok()) { return; }
			lastReceived = now;
			HandleData(reader, now);
		}
		return;
	default:
		return;
	}
}

void BabyDollNet::HandleData(NetReader& reader, double now)
{
	const std::uint32_t ack = reader.U32();
	const std::uint16_t count = reader.U16();
	if (!reader.Ok()) { return; }

	while (!outgoing.empty() && outgoing.front().sequence <= ack)
	{
		const Outgoing& done = outgoing.front();
		if (!done.resent && done.firstSent >= 0.0)
		{
			rtt = rtt * 0.875 + (now - done.firstSent) * 0.125;
		}
		outgoing.pop_front();
	}

	for (std::uint16_t index = 0; index < count; ++index)
	{
		const std::uint32_t sequence = reader.U32();
		const std::uint16_t length = reader.U16();
		if (!reader.Ok()) { return; }
		std::vector<std::uint8_t> message(length);
		for (std::uint16_t byte = 0; byte < length; ++byte) { message[byte] = reader.U8(); }
		if (!reader.Ok()) { return; }
		ackDirty = true;
		if (sequence < nextExpected) { continue; }
		if (sequence == nextExpected)
		{
			delivered.push_back(std::move(message));
			++nextExpected;
			for (auto found = early.find(nextExpected); found != early.end(); found = early.find(nextExpected))
			{
				delivered.push_back(std::move(found->second));
				early.erase(found);
				++nextExpected;
			}
		}
		else if (early.size() < 8192) { early.emplace(sequence, std::move(message)); }
	}
}

void BabyDollNet::Flush(double now)
{
	if (!connected) { return; }
	const double resendAfter = (std::max)(0.06, rtt * 2.0);
	NetWriter datagram;
	std::uint16_t count = 0;
	int datagrams = 0;
	const auto begin = [&]
	{
		datagram.bytes.clear();
		datagram.U32(Magic);
		datagram.U8(PacketData);
		datagram.U32(session);
		datagram.U32(nextExpected - 1);
		datagram.U16(0);
		count = 0;
	};
	const auto finish = [&]
	{
		std::memcpy(datagram.bytes.data() + DataHeader - 2, &count, sizeof(count));
		SendRaw(datagram.bytes.data(), datagram.bytes.size(), peerAddress, peerPort);
		++datagrams;
		ackDirty = false;
	};
	begin();
	for (Outgoing& entry : outgoing)
	{
		if (entry.lastSent >= 0.0 && now - entry.lastSent < resendAfter) { continue; }
		if (datagram.bytes.size() + MessageHeader + entry.data.size() > BabyDollNetConfig::MaxDatagram)
		{
			finish();
			if (datagrams >= 64) { return; }
			begin();
		}
		datagram.U32(entry.sequence);
		datagram.U16(static_cast<std::uint16_t>(entry.data.size()));
		datagram.bytes.insert(datagram.bytes.end(), entry.data.begin(), entry.data.end());
		++count;
		if (entry.lastSent >= 0.0) { entry.resent = true; }
		else { entry.firstSent = now; }
		entry.lastSent = now;
	}
	// 보낼 메시지가 없어도 받은 것을 확인해 주고, 연결이 살아 있음을 알린다.
	if (count > 0 || ackDirty || now - lastSent > 0.1) { finish(); }
}

std::vector<std::string> BabyDollNet::LocalAddresses()
{
	std::vector<std::string> result;
	std::string ignored;
	if (!AcquireWinsock(ignored)) { return result; }
	char name[256] = {};
	if (gethostname(name, sizeof(name)) == 0)
	{
		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		addrinfo* found = nullptr;
		if (getaddrinfo(name, nullptr, &hints, &found) == 0)
		{
			for (addrinfo* entry = found; entry != nullptr; entry = entry->ai_next)
			{
				const auto* address = reinterpret_cast<const sockaddr_in*>(entry->ai_addr);
				const std::string text = AddressText(address->sin_addr.s_addr);
				if (std::find(result.begin(), result.end(), text) == result.end()) { result.push_back(text); }
			}
			freeaddrinfo(found);
		}
	}
	ReleaseWinsock();
	return result;
}

std::string BabyDollNet::ComputerName()
{
	char name[256] = {};
	DWORD size = sizeof(name);
	if (GetComputerNameA(name, &size)) { return name; }
	return "BabyDoll host";
}
