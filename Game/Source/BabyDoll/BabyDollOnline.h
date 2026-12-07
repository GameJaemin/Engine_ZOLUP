#pragma once

#include "BabyDollNet.h"
#include "ObjectSoundComponent.h"
#include "Core/Math/Transform.h"

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

/**
 * 두 PC 온라인 협동(LAN) 세션 상태다. 기존 로컬 플레이는 이 객체가 없을 때 그대로 동작한다.
 *
 * 방식: 호스트가 고정 틱으로 게임을 계산하고 v4 진행·물리·카메라 상태와 소리 이벤트를 전송한다.
 * 참가자는 받은 상태를 적용하고 확인 해시를 회신한다.
 *
 * 역할: 호스트 = P1(S 왼발, T 상호작용, Space). 참가자 = P2(S 또는 마침표 오른발, 마우스 시야).
 */
struct BabyDollOnlineLaunch
{
	bool host = false;
	bool join = false;
	std::string address = "127.0.0.1";
	// 자동 시험: 두 창이 봇 입력으로 걷고 보며 해시 비교 결과를 로그에 남긴 뒤 종료한다.
	bool autoTest = false;
	float autoTestSeconds = 45.0f;
	bool v4Scenario = false, expectReject = false, mismatch = false;
};

enum class OnlineMessage : std::uint8_t
{
	// 호스트 → 참가자
	Welcome = 1,
	Reject = 2,
	Start = 3,
	Paused = 5,
	CloseMap = 6,
	StateChunk = 8,
	StateAck = 9,
	// 참가자 → 호스트
	Hello = 101,
	Input = 102,
	PauseRequest = 103,
	Desync = 104,
	ScenarioInput = 105,
};

/** 호스트의 한 고정 틱에 합쳐 적용할 입력이다. */
struct OnlineTick
{
	std::vector<int> feet;
	bool interact = false;
	bool interactHeld = false;
	bool pulse = false;
	float lookYaw = 0.0f;
	float lookPitch = 0.0f;
};

/** 참가자가 받은 시뮬레이션 관련 메시지다. 받은 순서대로 실행한다. */
struct OnlineEvent
{
	OnlineMessage type = OnlineMessage::Start;
	bool flag = false;
	std::uint32_t number = 0;
	std::uint64_t hash = 0;
	std::uint32_t stateID = 0;
	std::vector<std::uint8_t> state;
};

struct BabyDollOnline
{
	BabyDollNet net;
	BabyDollOnlineLaunch launch;
	std::string fingerprint;
	std::string status;
	std::vector<std::string> localAddresses;
	char joinAddress[64] = "192.168.";

	// 호스트: 참가자 확인 완료. 참가자: 호스트가 받아 줌.
	bool peerReady = false;
	// 이 세션에서 판을 시작했다.
	bool started = false;
	std::uint32_t tick = 0;

	// 호스트: 아직 틱에 넣지 않은 참가자 시야 입력과 일시정지 요청.
	float lookYaw = 0.0f;
	float lookPitch = 0.0f;
	bool pauseRequested = false;
	bool sentPaused = true;

	// 참가자: 실행을 기다리는 메시지.
	std::deque<OnlineEvent> queue;

	// 동기화 검사
	std::uint32_t hashChecks = 0;
	bool desync = false;
	std::uint32_t desyncTick = 0;

	// V4 host-authoritative snapshots; fragments are bounded and ordered by the transport.
	std::uint32_t stateID = 0, receivedStateID = 0, assemblingID = 0;
	std::uint32_t assemblingTick = 0, assemblingBytes = 0;
	std::uint16_t assemblingNext = 0, assemblingCount = 0;
	std::uint64_t assemblingHash = 0, assemblingChecksum = 0;
	std::vector<std::uint8_t> assembling;
	std::map<std::uint32_t, std::uint64_t> sentStates;
	std::vector<ObjectAudioEvent> audioEvents;
	Transform remoteCamera;
	float remoteFov = 80;
	bool hasRemoteCamera = false;
	bool autoFinishing = false;
	std::uint32_t finalStateID = 0;
	double finalWaitUntil = 0;
	double nextStateAt = 0, retryAt = 0, autoStartedAt = -1, createdAt = 0;
	int scenarioStage = 0, connections = 0, rejections = 0;
	std::uint32_t scenarioCoverage = 0;
	// 자동 시험
	double startedAt = -1.0;
	double nextBotFoot = 0.0;
	bool autoTestDone = false;
	double now = 0.0;
};
