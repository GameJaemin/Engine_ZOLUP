#pragma once

#include "Core/Math/Vector3.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

enum class StitchState { Patrol, Suspicious, Chase };
enum class StitchAction { Moving, Waiting, Listening, Looking, Roaring, Smashing };
enum class PlayerMode { Moving, Fallen, Hidden, Exiting, Caught, Ladder, Crawling, Hanging };
enum class SoundKind { Foot, Heart, Mistake, Object, Lure, Forced };

struct PrototypeConfig
{
	bool v4Rules = false;
	float monsterRadius = 60.0f;
	float maxSpeed = 680.0f;
	float minimumWalkSpeed = 200.0f;
	float dollStrideLength = 135.0f;
	float dollStepSwing = 30.0f;
	float dollBodyBob = 2.0f;
	float dollTurnLean = 6.0f;
	float accelerationTime = 3.3f;
	float rhythmWindow = 0.75f;
	float fastInterval = 0.17f;
	float momentumDecay = 0.9f;
	// v5 7.1·8.1: Walk → Run (Run_L/R) at WalkToRunSpeed, Run → Sprint (Sprint_L/R) at RunToSprintSpeed.
	float walkToRunSpeed = 300.0f;
	float runToSprintSpeed = 480.0f;
	// v5 7.3·8.1: standing still with Stitch this close (same floor) plays Idle_Scared.
	float scaredIdleRadius = 1000.0f;
	// v5 8.3: TopSpeedRatio and HeartSprintHoldTime.
	float topSpeedRatio = 0.95f;
	float heartSprintHoldTime = 3.0f;
	// 발 입력 한 번이 몸을 미는 시간. 이 시간이 지나면 다음 발까지 멈춰 한 번에 한 걸음만 나간다.
	float stepMoveTime = 0.38f;
	// 같은 문을 연타할 때 다음 사용을 받기까지 기다리는 시간.
	float doorUseCooldown = 1.2f; // v5 7.3: Interact_Door 1.2 s
	float playerRadius = 30.0f;
	float playerHeight = 120.0f;
	float fallenTime = 1.5f;
	float stumbleTime = 0.28f;
	float stumbleMashSpeed = 100.0f;
	float gripRecoverRate = 2.0f;
	float lureDistance = 500.0f;
	float lureDuration = 2.5f;
	float approachRoarDistance = 0.0f;
	std::vector<float> floorHeights{0.0f, 640.0f};
	int FloorAt(float height) const
	{
		return (std::max)(0, static_cast<int>(std::upper_bound(floorHeights.begin(), floorHeights.end(), height + 1.0f) - floorHeights.begin()) - 1);
	}
	float heartRest = 72.0f;
	float heartAudible = 100.0f;
	float heartRunPeak = 120.0f;
	float heartMaximum = 150.0f;
	float heartFearRadius = 1000.0f;
	float heartFearRise = 10.0f;
	float heartHideDrop = 4.0f;
	float heartIdleDrop = 2.5f;
	float footRadiusMinimum = 50.0f;
	float footRadiusMaximum = 408.0f;
	float heartRadiusMinimum = 50.0f;
	float heartRadiusMaximum = 1500.0f;
	float soundCurveExponent = 2.0f;
	float ladderStep = 42.0f;
	float ladderSlip = 90.0f;
	float ladderNoiseCount = 5.0f;
	float hangDuration = 10.0f;
	float crawlSpeed = 175.0f;
	bool linkCalmToHideSuspicion = true;
	float patrolSpeed = 170.0f;
	float chaseSpeed = 400.0f;
	float suspiciousSpeed = 600.0f;
	// v5 8.5: while suspicious, within this distance of the player he slows to ChaseSpeed.
	float suspiciousSlowRadius = 500.0f;
	float monsterAcceleration = 650.0f;
	float monsterBraking = 1100.0f;
	float monsterTurnRate = 220.0f;
	float monsterTurnAcceleration = 900.0f;
	float monsterLookAhead = 140.0f;
	// glTF +X 정면은 엔진 로더의 X 반전 뒤 -X가 되어 +90도 보정이 필요하다.
	float monsterVisualYawOffset = 90.0f;
	float catchDistance = 130.0f;
	float calmTime = 2.0f;
	float hideSuspicionRadius = 300.0f;
	float hideSuspicionTime = 2.0f;
	float searchTimeout = 3.0f;
	float smashTime = 1.4f;
	// 부수기의 첫 내리치기 시각(초). 이때 망가진 모습, smashTime에 둘째 내리치기로 부서진다.
	float smashStrikeTime = 0.7f;
	float roarTime = 2.0f;
	float listenTime = 1.3f;
	float lookTime = 2.2f;
	float patrolWait = 2.2f;
	float hideExitTime = 1.0f;
	float wrongSoundRadius = 4500.0f;
	float chaseStartDistance = 1000.0f;
	float mouseSensitivity = 0.13f;
	// 설정 "마우스 상하 반전": 마우스를 위로 밀면 시선이 아래로 간다.
	bool invertMouseY = false;
	float cameraDistance = 430.0f;
	float cameraShoulder = 35.0f;
	float runningCameraDistance = 560.0f;
	float cameraFov = 80.0f;
	float runningCameraFov = 96.0f;
	float cameraFollow = 16.0f;
	float cameraLookResponse = 35.0f;
	// Third-person conveniences. These defaults keep older maps as they were; a
	// placed Player prefab sets them from its ThirdPersonCameraComponent.
	float cameraAimHeight = 195.0f; // 120cm head + 75cm (UIUX v5 prompt)
	float cameraVerticalOffset = 10.0f;
	float cameraMaxLag = 60.0f;
	float cameraPitchMin = -45.0f, cameraPitchMax = 65.0f;
	float cameraCollisionRadius = 18.0f;
	float cameraIgnoreThinObstacles = 0.0f; // cm: thinner props (both x and z) do not pull the camera in
	float cameraRecenterDelay = 0.0f;       // s without mouse look before turning behind the player (0 = off)
	float cameraRecenterSpeed = 2.0f;
	float cameraHideCharacterDistance = 0.0f; // cm: hide the character when the camera is closer (0 = off)
	float rearWidth = 512.0f;
	float rearHeight = 288.0f;
	float rearSaturation = 0.35f;
	float rearGrain = 0.8f;
	float rearHold = 5.0f;
	float rearFarDistance = 1500.0f;
	float rearNearDistance = 250.0f;
	float rearCameraDistance = 470.0f;
	float rearClosestDistance = 230.0f;
	float rearCameraHeight = 60.0f;
	float rearAimHeight = 45.0f;
	float rearHalfWidth = 260.0f;
	float rearHalfHeight = 230.0f;
	float rearCloseFill = 0.45f;
	float rearFollow = 10.0f;
	float lampDarkRadius = 1500.0f;
	float lampFlickerTime = 0.6f;
	float lampIntensity = 1.5f;
	float ambientIntensity = 0.025f;
	float directionalIntensity = 0.0f;
	float lampRange = 1050.0f;
	float propDropHeight = 380.0f;
	float caughtDuration = 1.8f;
	float caughtFaceHeight = 250.0f;
	float caughtCameraDistance = 70.0f;
	float caughtFov = 48.0f;
	float caughtTentacleDistance = 420.0f;
	float caughtTentacleMinimumDistance = 380.0f;
	float caughtTentacleAimHeight = 225.0f;
	float caughtTentacleFov = 54.0f;
	float caughtShakeStrength = 14.0f;
	float caughtShakeAngle = 8.0f;
	// Stitch's arm lands (table strike, radio/duck/door broken): a short thud of the camera.
	float smashShakeStrength = 7.0f;
	float smashShakeAngle = 1.8f;
	float smashShakeTime = 0.45f;
	float smashShakeRange = 1500.0f;
	float caughtFadeStart = 1.15f;
	float caughtFadeTime = 0.35f;
};

struct PrototypeCommand
{
	// 엔진이 기록한 순서대로 보관한다. 0은 왼발, 1은 오른발이다.
	std::vector<int> feet;
	float mouseX = 0.0f;
	float mouseY = 0.0f;
	float forward = 0.0f;
	float right = 0.0f;
	bool run = false;
	bool interact = false;
	bool interactHeld = false;
	bool pulse = false;
	bool skip = false; // 연출 건너뛰기 (Space / Enter)
};

/** 카메라 수명과 구도를 GPU 없이 검사할 수 있는 값 상태다. */
struct RearViewState
{
	float remaining = 0.0f;
	bool visible = false;
	void Step(bool chasing, float deltaTime, float hold)
	{
		remaining = chasing ? hold : (std::max)(0.0f, remaining - deltaTime);
		visible = chasing || remaining > 0.0f;
	}
	float GetPush(float distance, const PrototypeConfig& config) const
	{
		return std::clamp((config.rearFarDistance - distance) / (config.rearFarDistance - config.rearNearDistance), 0.0f, 1.0f);
	}
};

namespace PrototypeMath
{
	inline float Length(const Vector3& value) { return std::sqrt(value.Dot(value)); }
	inline float Distance(const Vector3& a, const Vector3& b) { return Length({ a.x - b.x, 0.0f, a.z - b.z }); }
	inline float Response(float rate, float deltaTime) { return 1.0f - std::exp(-rate * deltaTime); }
	inline Vector3 Direction(float yaw)
	{
		const float radians = yaw * 0.01745329252f;
		return { std::sin(radians), 0.0f, std::cos(radians) };
	}
	inline float ApproachAngle(float from, float to, float alpha) { return from + std::remainder(to - from, 360.0f) * alpha; }
	inline const char* StateName(StitchState state)
	{
		switch (state)
		{
		case StitchState::Patrol: return "PATROL";
		case StitchState::Suspicious: return "SUSPICIOUS";
		case StitchState::Chase: return "CHASE";
		}
		return "UNKNOWN";
	}
}

/** Prototype.json의 숫자 항목 하나. editorLabel이 있으면 맵의 GameRulesComponent에서도 같은 key로 편집한다. */
struct PrototypeTuningField
{
	const char* key;
	float PrototypeConfig::* member;
	float minimum;
	float maximum;
	const char* editorLabel = nullptr;
};

/** Prototype.json이 읽는 모든 숫자 항목과 허용 범위. JSON 로더와 GameRules 편집이 같은 목록을 쓴다. */
const std::vector<PrototypeTuningField>& PrototypeTuningFields();

/** 항목 사이의 관계(심박 순서, 최소/최대 반경 등)를 검사한다. 실패하면 error에 한글 이유를 적는다. */
bool ValidatePrototypeConfig(const PrototypeConfig& config, std::string& error);

/** 실패 시 부분 적용하지 않고 기본값을 보존한다. JSON 경로는 저장소 루트 기준이다. */
bool LoadPrototypeConfig(PrototypeConfig& config);
