#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <vector>

/**
 * BabyDoll 온라인 협동용 LAN 전송 계층이다. 게임 코드만으로 Winsock UDP를 쓴다.
 * - 같은 네트워크(핫스팟 포함)에서 브로드캐스트로 호스트를 찾는다. 인터넷이 필요 없다.
 * - 연결된 상대와 순서와 도착을 보장하는 메시지 채널 하나를 제공한다(재전송, 누적 확인).
 * 메인 스레드에서만 사용한다.
 */
namespace BabyDollNetConfig
{
	inline constexpr std::uint16_t DefaultPort = 47770;
	inline constexpr std::uint32_t ProtocolVersion = 1;
	// 이더넷 MTU 아래로 유지해 단편화를 피한다.
	inline constexpr std::size_t MaxDatagram = 1200;
	inline constexpr std::size_t MaxMessage = 1000;
	inline constexpr double TimeoutSeconds = 6.0;
}

/** 리틀엔디언 바이트 기록기다. 두 PC가 모두 x64 Windows이므로 값을 그대로 복사한다. */
class NetWriter
{
public:
	std::vector<std::uint8_t> bytes;
	template <typename T> void Put(const T& value)
	{
		const std::size_t at = bytes.size();
		bytes.resize(at + sizeof(T));
		std::memcpy(bytes.data() + at, &value, sizeof(T));
	}
	void U8(std::uint8_t v) { Put(v); }
	void U16(std::uint16_t v) { Put(v); }
	void U32(std::uint32_t v) { Put(v); }
	void U64(std::uint64_t v) { Put(v); }
	void F32(float v) { Put(v); }
	void Str(const std::string& text)
	{
		const std::uint16_t length = static_cast<std::uint16_t>((std::min)(text.size(), std::size_t{ 512 }));
		U16(length);
		bytes.insert(bytes.end(), text.begin(), text.begin() + length);
	}
};

/** 범위를 넘으면 0을 돌려주고 Ok()가 false가 된다. */
class NetReader
{
public:
	NetReader(const std::uint8_t* inData, std::size_t inSize) : data(inData), size(inSize) {}
	explicit NetReader(const std::vector<std::uint8_t>& buffer) : data(buffer.data()), size(buffer.size()) {}
	template <typename T> T Get()
	{
		T value{};
		if (!ok || position + sizeof(T) > size) { ok = false; return value; }
		std::memcpy(&value, data + position, sizeof(T));
		position += sizeof(T);
		return value;
	}
	std::uint8_t U8() { return Get<std::uint8_t>(); }
	std::uint16_t U16() { return Get<std::uint16_t>(); }
	std::uint32_t U32() { return Get<std::uint32_t>(); }
	std::uint64_t U64() { return Get<std::uint64_t>(); }
	float F32() { return Get<float>(); }
	std::string Str()
	{
		const std::uint16_t length = U16();
		if (!ok || position + length > size) { ok = false; return {}; }
		std::string text(reinterpret_cast<const char*>(data + position), length);
		position += length;
		return text;
	}
	bool Ok() const { return ok; }
	bool AtEnd() const { return position == size; }

private:
	const std::uint8_t* data = nullptr;
	std::size_t size = 0;
	std::size_t position = 0;
	bool ok = true;
};

enum class NetRole { None, Host, Guest };

struct NetHostInfo
{
	std::string address;
	std::string name;
	double lastSeen = 0.0;
};

class BabyDollNet
{
public:
	BabyDollNet();
	~BabyDollNet();
	BabyDollNet(const BabyDollNet&) = delete;
	BabyDollNet& operator=(const BabyDollNet&) = delete;

	/** 호스트로 port에서 기다린다. 실패하면 GetError()에 이유가 남는다. */
	bool StartHost(std::uint16_t port = BabyDollNetConfig::DefaultPort);
	/** 참가자로 임의 포트를 열고 호스트 찾기를 시작한다. */
	bool StartGuest(std::uint16_t hostPort = BabyDollNetConfig::DefaultPort);
	/** 참가자: address(IPv4 문자열)의 호스트에 연결을 시도한다. */
	bool Connect(const std::string& address);
	void Close();

	/** 받기, 찾기 응답, 재전송, 연결 유지와 끊김 판정을 처리한다. 프레임마다 호출한다. */
	void Update(double now);

	/** 연결된 상대에게 순서 보장 메시지를 보낸다. 연결 전이면 버린다. */
	void Send(const std::vector<std::uint8_t>& message);
	/** 순서대로 도착한 메시지를 꺼낸다. */
	std::vector<std::vector<std::uint8_t>> TakeMessages();

	/** 이번 Update에서 연결이 생기거나 끊겼는지다. 읽으면 지워진다. */
	bool TakeConnected();
	bool TakeDisconnected();

	NetRole GetRole() const { return role; }
	bool IsOpen() const { return socketHandle != InvalidSocket; }
	bool IsConnected() const { return connected; }
	bool IsConnecting() const { return role == NetRole::Guest && !connected && hasPeer; }
	const std::string& GetPeerAddress() const { return peerText; }
	float GetRttMs() const { return static_cast<float>(rtt * 1000.0); }
	std::size_t GetUnacked() const { return outgoing.size(); }
	const std::vector<NetHostInfo>& GetHosts() const { return hosts; }
	const std::string& GetError() const { return error; }
	std::uint16_t GetPort() const { return port; }
	static std::vector<std::string> LocalAddresses();
	static std::string ComputerName();

private:
	static constexpr std::uintptr_t InvalidSocket = ~std::uintptr_t{ 0 };

	struct Outgoing
	{
		std::uint32_t sequence = 0;
		std::vector<std::uint8_t> data;
		double firstSent = -1.0;
		double lastSent = -1.0;
		bool resent = false;
	};

	bool OpenSocket(std::uint16_t bindPort, bool broadcast);
	void SendRaw(const std::uint8_t* data, std::size_t size, std::uint32_t address, std::uint16_t toPort);
	void SendControl(std::uint8_t type, std::uint32_t address, std::uint16_t toPort);
	void HandlePacket(const std::uint8_t* data, std::size_t size, std::uint32_t address, std::uint16_t fromPort, double now);
	void HandleData(NetReader& reader, double now);
	void Flush(double now);
	void ResetChannel();
	void SetPeer(std::uint32_t address, std::uint16_t peerPort);
	void Disconnect();

	std::uintptr_t socketHandle = InvalidSocket;
	NetRole role = NetRole::None;
	std::uint16_t port = 0;
	std::uint16_t hostPort = BabyDollNetConfig::DefaultPort;
	std::string error;

	bool hasPeer = false;
	bool connected = false;
	bool connectedEvent = false;
	bool disconnectedEvent = false;
	std::uint32_t peerAddress = 0;
	std::uint16_t peerPort = 0;
	std::string peerText;
	std::uint32_t session = 0;
	double lastReceived = 0.0;
	double lastSent = 0.0;
	double lastConnectAttempt = -10.0;
	double lastDiscover = -10.0;
	double clock = 0.0;

	// 순서 보장 채널이다. 번호는 1부터 쓴다. 확인 0은 아직 받은 것이 없다는 뜻이다.
	std::uint32_t nextSend = 1;
	std::deque<Outgoing> outgoing;
	std::uint32_t nextExpected = 1;
	std::map<std::uint32_t, std::vector<std::uint8_t>> early;
	std::vector<std::vector<std::uint8_t>> delivered;
	bool ackDirty = false;
	double rtt = 0.05;

	std::vector<NetHostInfo> hosts;
};
