#include "PrototypeTypes.h"
#include "EscapeScenario.h"

#include "Core/Log.h"
#include "Paths.h"

#include <rapidjson/document.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

const std::vector<PrototypeTuningField>& PrototypeTuningFields()
{
	// editorLabel이 없는 항목은 JSON에서만 바꾼다: GameRules의 다른 key가 이미 덮어쓰는 값
	// (maxSpeed=runSpeed, patrol/chase/suspicious=patrol1·chase1…, catchDistance=catchDistance1·2,
	// playerRadius, minimumWalkSpeed, cameraDistance, runningCameraDistance, ambient/directional),
	// 맵마다 따로 두는 값(lamp*: 배치된 조명의 ProximityLightComponent), 삭제된 기능(ladder*, hang*, grip*, fallen*),
	// 아트·렌더 설정(인형 걸음 모양, monsterVisualYawOffset, rearWidth/Height, propDropHeight, playerHeight).
	static const std::vector<PrototypeTuningField> fields{
		{ "maxSpeed", &PrototypeConfig::maxSpeed, 1.0f, 2000.0f },
		{ "minimumWalkSpeed", &PrototypeConfig::minimumWalkSpeed, 1.0f, 2000.0f },
		{ "dollStrideLength", &PrototypeConfig::dollStrideLength, 60.0f, 300.0f },
		{ "dollStepSwing", &PrototypeConfig::dollStepSwing, 0.0f, 50.0f },
		{ "dollBodyBob", &PrototypeConfig::dollBodyBob, 0.0f, 6.0f },
		{ "dollTurnLean", &PrototypeConfig::dollTurnLean, 0.0f, 15.0f },
		{ "accelerationTime", &PrototypeConfig::accelerationTime, 0.1f, 20.0f, "이동 / 최고 속도까지 걸리는 시간 초" },
		{ "rhythmWindow", &PrototypeConfig::rhythmWindow, 0.1f, 3.0f, "이동 / 걸음 박자가 끊기는 간격 초" },
		{ "fastInterval", &PrototypeConfig::fastInterval, 0.05f, 1.0f, "이동 / 가장 빠른 걸음 간격 초" },
		{ "momentumDecay", &PrototypeConfig::momentumDecay, 0.01f, 10.0f, "이동 / 입력 없을 때 감속 (초당 비율)" },
		{ "stepMoveTime", &PrototypeConfig::stepMoveTime, 0.1f, 1.5f, "이동 / 발 한 번에 움직이는 시간 초" },
		{ "walkToRunSpeed", &PrototypeConfig::walkToRunSpeed, 1.0f, 2000.0f, "이동 / 달리기 클립 시작 속도 (WalkToRunSpeed)" },
		{ "runToSprintSpeed", &PrototypeConfig::runToSprintSpeed, 1.0f, 2000.0f, "이동 / 전력 질주 클립 시작 속도 (RunToSprintSpeed)" },
		{ "scaredIdleRadius", &PrototypeConfig::scaredIdleRadius, 0.0f, 10000.0f, "애니메이션 / 겁먹은 대기 반경 cm (ScaredIdleRadius)" },
		{ "doorUseCooldown", &PrototypeConfig::doorUseCooldown, 0.0f, 5.0f, "상호작용 / 문 연타 대기 시간 초" },
		{ "playerRadius", &PrototypeConfig::playerRadius, 5.0f, 50.0f },
		{ "playerHeight", &PrototypeConfig::playerHeight, 60.0f, 150.0f },
		{ "fallenTime", &PrototypeConfig::fallenTime, 0.1f, 10.0f },
		{ "stumbleTime", &PrototypeConfig::stumbleTime, 0.01f, 3.0f, "이동 / 발 삐끗 시간 초" },
		{ "stumbleMashSpeed", &PrototypeConfig::stumbleMashSpeed, 1.0f, 680.0f, "이동 / 같은 발 연타 속도" },
		{ "gripRecoverRate", &PrototypeConfig::gripRecoverRate, 0.0f, 60.0f },
		{ "lureDistance", &PrototypeConfig::lureDistance, 1.0f, 4000.0f },
		{ "lureDuration", &PrototypeConfig::lureDuration, 0.1f, 30.0f },
		{ "approachRoarDistance", &PrototypeConfig::approachRoarDistance, 0.0f, 3000.0f, "적 행동 / 접근 포효 거리 cm (0=끔)" },
		{ "heartRest", &PrototypeConfig::heartRest, 1.0f, 300.0f, "심박 / 평상시 BPM" },
		{ "heartAudible", &PrototypeConfig::heartAudible, 1.0f, 300.0f, "심박 / 소리 나기 시작 BPM" },
		{ "heartRunPeak", &PrototypeConfig::heartRunPeak, 1.0f, 300.0f, "심박 / 달리기 최고 BPM" },
		{ "heartMaximum", &PrototypeConfig::heartMaximum, 1.0f, 300.0f, "심박 / 최대 BPM" },
		{ "heartFearRadius", &PrototypeConfig::heartFearRadius, 1.0f, 10000.0f, "심박 / 공포 반경 cm" },
		{ "heartFearRise", &PrototypeConfig::heartFearRise, 0.0f, 100.0f, "심박 / 공포 상승 BPM/초" },
		{ "heartHideDrop", &PrototypeConfig::heartHideDrop, 0.0f, 100.0f, "심박 / 숨었을 때 하강 BPM/초" },
		{ "heartIdleDrop", &PrototypeConfig::heartIdleDrop, 0.0f, 100.0f, "심박 / 멈췄을 때 하강 BPM/초" },
		{ "topSpeedRatio", &PrototypeConfig::topSpeedRatio, 0.5f, 1.0f, "심박 / 최고 속도 판정 비율 (TopSpeedRatio)" },
		{ "heartSprintHoldTime", &PrototypeConfig::heartSprintHoldTime, 0.1f, 20.0f, "심박 / 최고 속도 유지 시간 초 (HeartSprintHoldTime)" },
		{ "footRadiusMinimum", &PrototypeConfig::footRadiusMinimum, 0.0f, 10000.0f, "소리 / 발소리 최소 반경 cm" },
		{ "footRadiusMaximum", &PrototypeConfig::footRadiusMaximum, 0.0f, 10000.0f, "소리 / 발소리 최대 반경 cm" },
		{ "heartRadiusMinimum", &PrototypeConfig::heartRadiusMinimum, 0.0f, 10000.0f, "소리 / 심장 소리 최소 반경 cm" },
		{ "heartRadiusMaximum", &PrototypeConfig::heartRadiusMaximum, 0.0f, 10000.0f, "소리 / 심장 소리 최대 반경 cm" },
		{ "soundCurveExponent", &PrototypeConfig::soundCurveExponent, 0.1f, 8.0f, "소리 / 반경 곡선 지수" },
		{ "ladderStep", &PrototypeConfig::ladderStep, 1.0f, 100.0f },
		{ "ladderSlip", &PrototypeConfig::ladderSlip, 1.0f, 300.0f },
		{ "ladderNoiseCount", &PrototypeConfig::ladderNoiseCount, 1.0f, 100.0f },
		{ "hangDuration", &PrototypeConfig::hangDuration, 0.1f, 60.0f },
		{ "crawlSpeed", &PrototypeConfig::crawlSpeed, 1.0f, 300.0f, "이동 / 기어가기 속도" },
		{ "patrolSpeed", &PrototypeConfig::patrolSpeed, 1.0f, 1000.0f },
		{ "chaseSpeed", &PrototypeConfig::chaseSpeed, 1.0f, 1500.0f },
		{ "suspiciousSpeed", &PrototypeConfig::suspiciousSpeed, 1.0f, 1500.0f },
		{ "suspiciousSlowRadius", &PrototypeConfig::suspiciousSlowRadius, 0.0f, 5000.0f, "적 행동 / 의심 중 감속 반경 cm (SuspiciousSlowRadius)" },
		{ "monsterAcceleration", &PrototypeConfig::monsterAcceleration, 50.0f, 5000.0f, "적 움직임 / 가속 cm/s²" },
		{ "monsterBraking", &PrototypeConfig::monsterBraking, 50.0f, 5000.0f, "적 움직임 / 감속 cm/s²" },
		{ "monsterTurnRate", &PrototypeConfig::monsterTurnRate, 30.0f, 720.0f, "적 움직임 / 회전 속도 도/초" },
		{ "monsterTurnAcceleration", &PrototypeConfig::monsterTurnAcceleration, 60.0f, 4000.0f, "적 움직임 / 회전 가속 도/초²" },
		{ "monsterLookAhead", &PrototypeConfig::monsterLookAhead, 50.0f, 400.0f, "적 움직임 / 경로 앞보기 거리 cm" },
		{ "monsterVisualYawOffset", &PrototypeConfig::monsterVisualYawOffset, -180.0f, 180.0f },
		{ "catchDistance", &PrototypeConfig::catchDistance, 1.0f, 300.0f },
		{ "calmTime", &PrototypeConfig::calmTime, 0.1f, 20.0f },
		{ "hideSuspicionRadius", &PrototypeConfig::hideSuspicionRadius, 100.0f, 600.0f, "은신 / 숨은 곳 의심 반경 cm" },
		{ "hideSuspicionTime", &PrototypeConfig::hideSuspicionTime, 0.1f, 20.0f, "은신 / 의심으로 바뀌는 시간 초" },
		{ "searchTimeout", &PrototypeConfig::searchTimeout, 0.1f, 30.0f, "적 행동 / 마지막 지점 수색 초" },
		{ "smashTime", &PrototypeConfig::smashTime, 0.1f, 10.0f, "은신 / 테이블 부수는 시간 초" },
		{ "smashStrikeTime", &PrototypeConfig::smashStrikeTime, 0.0f, 10.0f, "은신 / 첫 내리치기 시각 초 (망가진 모습으로 바뀜)" },
		{ "roarTime", &PrototypeConfig::roarTime, 0.1f, 10.0f, "적 행동 / 포효 시간 초" },
		{ "listenTime", &PrototypeConfig::listenTime, 0.1f, 10.0f, "적 행동 / 소리 지점에서 듣기 초" },
		{ "lookTime", &PrototypeConfig::lookTime, 0.1f, 10.0f, "적 행동 / 두리번 시간 초" },
		{ "patrolWait", &PrototypeConfig::patrolWait, 0.1f, 10.0f, "적 행동 / 순찰 지점 대기 초" },
		{ "hideExitTime", &PrototypeConfig::hideExitTime, 0.1f, 5.0f, "은신 / 나오는 시간 초" },
		{ "wrongSoundRadius", &PrototypeConfig::wrongSoundRadius, 100.0f, 10000.0f, "소리 / 실수 소리 반경 cm" },
		{ "chaseStartDistance", &PrototypeConfig::chaseStartDistance, 100.0f, 5000.0f, "소리 / 실수 소리 추격 시작 거리 cm" },
		{ "mouseSensitivity", &PrototypeConfig::mouseSensitivity, 0.01f, 1.0f, "카메라 / 마우스 감도" },
		{ "cameraDistance", &PrototypeConfig::cameraDistance, 100.0f, 1200.0f },
		{ "cameraShoulder", &PrototypeConfig::cameraShoulder, 0.0f, 200.0f },
		{ "cameraAimHeight", &PrototypeConfig::cameraAimHeight, 0.0f, 400.0f, "카메라 / 기준점 높이 (발에서 cm)" },
		{ "cameraVerticalOffset", &PrototypeConfig::cameraVerticalOffset, 0.0f, 200.0f, "카메라 / 위쪽 오프셋 cm" },
		{ "cameraMaxLag", &PrototypeConfig::cameraMaxLag, 0.0f, 300.0f, "카메라 / 최대 지연 거리 cm" },
		{ "runningCameraDistance", &PrototypeConfig::runningCameraDistance, 100.0f, 1400.0f },
		{ "cameraFov", &PrototypeConfig::cameraFov, 35.0f, 110.0f, "카메라 / 화각" },
		{ "runningCameraFov", &PrototypeConfig::runningCameraFov, 35.0f, 120.0f, "카메라 / 달리기 화각" },
		{ "cameraFollow", &PrototypeConfig::cameraFollow, 1.0f, 60.0f, "카메라 / 따라가는 빠르기" },
		{ "cameraLookResponse", &PrototypeConfig::cameraLookResponse, 1.0f, 100.0f, "카메라 / 시점 반응 빠르기" },
		{ "rearWidth", &PrototypeConfig::rearWidth, 64.0f, 2048.0f },
		{ "rearHeight", &PrototypeConfig::rearHeight, 64.0f, 2048.0f },
		{ "rearSaturation", &PrototypeConfig::rearSaturation, 0.0f, 2.0f, "후방 CCTV / 채도" },
		{ "rearGrain", &PrototypeConfig::rearGrain, 0.0f, 1.0f, "후방 CCTV / 노이즈" },
		{ "rearHold", &PrototypeConfig::rearHold, 0.0f, 30.0f, "후방 CCTV / 추격 후 유지 초" },
		{ "rearFarDistance", &PrototypeConfig::rearFarDistance, 100.0f, 5000.0f, "후방 CCTV / 다가가기 시작 거리 cm" },
		{ "rearNearDistance", &PrototypeConfig::rearNearDistance, 50.0f, 3000.0f, "후방 CCTV / 최대로 다가가는 거리 cm" },
		{ "rearCameraDistance", &PrototypeConfig::rearCameraDistance, 50.0f, 1500.0f, "후방 CCTV / 적과 카메라 거리 cm" },
		{ "rearClosestDistance", &PrototypeConfig::rearClosestDistance, 50.0f, 1500.0f, "후방 CCTV / 가장 가까운 카메라 거리 cm" },
		{ "rearCameraHeight", &PrototypeConfig::rearCameraHeight, 0.0f, 400.0f, "후방 CCTV / 카메라 높이 cm" },
		{ "rearAimHeight", &PrototypeConfig::rearAimHeight, 0.0f, 300.0f, "후방 CCTV / 조준 높이 cm" },
		{ "rearHalfWidth", &PrototypeConfig::rearHalfWidth, 10.0f, 600.0f, "후방 CCTV / 적 화면 반폭 cm" },
		{ "rearHalfHeight", &PrototypeConfig::rearHalfHeight, 10.0f, 600.0f, "후방 CCTV / 적 화면 반높이 cm" },
		{ "rearCloseFill", &PrototypeConfig::rearCloseFill, 0.1f, 1.0f, "후방 CCTV / 화면 채움 비율" },
		{ "rearFollow", &PrototypeConfig::rearFollow, 1.0f, 60.0f, "후방 CCTV / 따라가는 빠르기" },
		{ "lampDarkRadius", &PrototypeConfig::lampDarkRadius, 50.0f, 5000.0f },
		{ "lampFlickerTime", &PrototypeConfig::lampFlickerTime, 0.05f, 5.0f },
		{ "lampIntensity", &PrototypeConfig::lampIntensity, 0.0f, 20.0f },
		{ "ambientIntensity", &PrototypeConfig::ambientIntensity, 0.0f, 2.0f },
		{ "directionalIntensity", &PrototypeConfig::directionalIntensity, 0.0f, 5.0f },
		{ "lampRange", &PrototypeConfig::lampRange, 100.0f, 4000.0f },
		{ "propDropHeight", &PrototypeConfig::propDropHeight, 150.0f, 500.0f },
		{ "caughtDuration", &PrototypeConfig::caughtDuration, 1.0f, 2.0f, "잡힘 연출 / 전체 길이 초" },
		{ "caughtFaceHeight", &PrototypeConfig::caughtFaceHeight, 100.0f, 400.0f, "잡힘 연출 / 얼굴 높이 cm" },
		{ "caughtCameraDistance", &PrototypeConfig::caughtCameraDistance, 60.0f, 250.0f, "잡힘 연출 / 카메라 거리 cm" },
		{ "caughtFov", &PrototypeConfig::caughtFov, 35.0f, 100.0f, "잡힘 연출 / 화각" },
		{ "caughtTentacleDistance", &PrototypeConfig::caughtTentacleDistance, 300.0f, 1000.0f, "잡힘 연출 / 촉수 카메라 거리 cm" },
		{ "caughtTentacleMinimumDistance", &PrototypeConfig::caughtTentacleMinimumDistance, 300.0f, 1000.0f, "잡힘 연출 / 촉수 카메라 최소 거리 cm" },
		{ "caughtTentacleAimHeight", &PrototypeConfig::caughtTentacleAimHeight, 100.0f, 300.0f, "잡힘 연출 / 촉수 조준 높이 cm" },
		{ "caughtTentacleFov", &PrototypeConfig::caughtTentacleFov, 35.0f, 100.0f, "잡힘 연출 / 촉수 화각" },
		{ "caughtShakeStrength", &PrototypeConfig::caughtShakeStrength, 0.0f, 16.0f, "잡힘 연출 / 흔들림 세기" },
		{ "caughtShakeAngle", &PrototypeConfig::caughtShakeAngle, 0.0f, 9.0f, "잡힘 연출 / 흔들림 각도" },
		{ "smashShakeStrength", &PrototypeConfig::smashShakeStrength, 0.0f, 30.0f, "부수기 / 내려칠 때 카메라 흔들림 세기 cm" },
		{ "smashShakeAngle", &PrototypeConfig::smashShakeAngle, 0.0f, 8.0f, "부수기 / 내려칠 때 카메라 흔들림 각도" },
		{ "smashShakeTime", &PrototypeConfig::smashShakeTime, 0.05f, 2.0f, "부수기 / 내려칠 때 카메라 흔들림 시간 초" },
		{ "smashShakeRange", &PrototypeConfig::smashShakeRange, 100.0f, 5000.0f, "부수기 / 흔들림이 닿는 거리 cm" },
		{ "caughtFadeStart", &PrototypeConfig::caughtFadeStart, 0.1f, 1.8f, "잡힘 연출 / 암전 시작 초" },
		{ "caughtFadeTime", &PrototypeConfig::caughtFadeTime, 0.1f, 1.0f, "잡힘 연출 / 암전 시간 초" }
	};
	return fields;
}

bool ValidatePrototypeConfig(const PrototypeConfig& c, std::string& error)
{
	auto fail = [&](const char* reason) { error = reason; return false; };
	if (c.minimumWalkSpeed > c.maxSpeed) { return fail("최소 보행 속도가 달리기 속도보다 큽니다"); }
	if (c.caughtTentacleMinimumDistance > c.caughtTentacleDistance) { return fail("잡힘 연출: 촉수 카메라 최소 거리가 거리보다 큽니다"); }
	if (!(c.heartRest < c.heartAudible && c.heartAudible <= c.heartRunPeak && c.heartRunPeak < c.heartMaximum)) { return fail("심박: 평상시 < 소리 시작 <= 달리기 최고 < 최대 순서여야 합니다"); }
	if (c.footRadiusMinimum > c.footRadiusMaximum) { return fail("소리: 발소리 최소 반경이 최대 반경보다 큽니다"); }
	if (c.heartRadiusMinimum > c.heartRadiusMaximum) { return fail("소리: 심장 소리 최소 반경이 최대 반경보다 큽니다"); }
	if (std::floor(c.ladderNoiseCount) != c.ladderNoiseCount) { return fail("ladderNoiseCount는 정수여야 합니다"); }
	if (c.walkToRunSpeed >= c.runToSprintSpeed) { return fail("이동: 달리기 클립 시작 속도가 전력 질주 시작 속도보다 낮아야 합니다"); }
	if (c.fastInterval >= c.rhythmWindow) { return fail("이동: 가장 빠른 걸음 간격이 박자 끊김 간격보다 짧아야 합니다"); }
	if (c.playerHeight < c.playerRadius * 2.0f) { return fail("플레이어 높이가 반지름의 두 배보다 작습니다"); }
	if (c.rearNearDistance >= c.rearFarDistance) { return fail("후방 CCTV: 최대로 다가가는 거리가 시작 거리보다 짧아야 합니다"); }
	if (c.rearClosestDistance > c.rearCameraDistance) { return fail("후방 CCTV: 가장 가까운 카메라 거리가 기본 거리보다 큽니다"); }
	if (std::floor(c.rearWidth) != c.rearWidth || std::floor(c.rearHeight) != c.rearHeight) { return fail("후방 CCTV 해상도는 정수여야 합니다"); }
	if (c.caughtFadeStart + c.caughtFadeTime + 0.1f > c.caughtDuration) { return fail("잡힘 연출: 암전 시작 + 암전 시간 + 0.1초가 전체 길이보다 깁니다"); }
	return true;
}

bool LoadPrototypeConfig(PrototypeConfig& config)
{
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/Prototype.json", path)) { return false; }
	std::ifstream file(path);
	if (!file) { return false; }
	const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	rapidjson::Document document;
	document.Parse(json.c_str());
	if (document.HasParseError() || !document.IsObject()) { return false; }
	PrototypeConfig candidate = config;
	if (document.HasMember("floorHeights"))
	{
		const auto& heights = document["floorHeights"];
		if (!heights.IsArray() || heights.Empty() || heights.Size() > 32) { return false; }
		candidate.floorHeights.clear();
		for (const auto& height : heights.GetArray())
		{
			if (!height.IsNumber() || !std::isfinite(height.GetFloat()) || std::abs(height.GetFloat()) > 100000.0f
				|| (!candidate.floorHeights.empty() && height.GetFloat() <= candidate.floorHeights.back() + 1.0f)) { return false; }
			candidate.floorHeights.push_back(height.GetFloat());
		}
	}
	for (const PrototypeTuningField& field : PrototypeTuningFields())
	{
		if (!document.HasMember(field.key)) { continue; }
		const rapidjson::Value& value = document[field.key];
		if (!value.IsNumber()) { return false; }
		const float number = value.GetFloat();
		if (!std::isfinite(number) || number < field.minimum || number > field.maximum) { return false; }
		candidate.*field.member = number;
	}
	if(document.HasMember("linkCalmToHideSuspicion"))
	{
		if(!document["linkCalmToHideSuspicion"].IsBool()) {return false;}
		candidate.linkCalmToHideSuspicion=document["linkCalmToHideSuspicion"].GetBool();
	}
	if(candidate.linkCalmToHideSuspicion) {candidate.calmTime=candidate.hideSuspicionTime;}
	std::string error;
	if (!ValidatePrototypeConfig(candidate, error)) { Log::Write(LogLevel::Error, "BabyDoll", "Prototype.json: " + error); return false; }
	config = candidate;
	Log::Write(LogLevel::Info, "BabyDoll", "Loaded prototype tuning");
	return true;
}

bool LoadEscapeLayout(EscapeLayout& layout)
{
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/Escape.json", path)) { return false; }
	std::ifstream file(path);
	if (!file) { return false; }
	const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	rapidjson::Document document;
	document.Parse(json.c_str());
	if (document.HasParseError() || !document.IsObject()) { return false; }
	EscapeLayout candidate = layout;
	struct Field { const char* name; float* value; float minimum; float maximum; };
	const Field fields[]{
		{ "keyX", &candidate.keyPosition.x, -2000.0f, -1100.0f },
		{ "keyZ", &candidate.keyPosition.z, 800.0f, 1500.0f },
		{ "escapeX", &candidate.escapePosition.x, 1200.0f, 2000.0f },
		{ "escapeZ", &candidate.escapePosition.z, -1300.0f, -900.0f },
		{ "interactionDistance", &candidate.interactionDistance, 100.0f, 280.0f },
		{ "escapeRadius", &candidate.escapeRadius, 80.0f, 250.0f }
	};
	for (const Field& field : fields)
	{
		if (!document.HasMember(field.name)) { continue; }
		const auto& value = document[field.name];
		if (!value.IsNumber() || !std::isfinite(value.GetFloat()) || value.GetFloat() < field.minimum || value.GetFloat() > field.maximum) { return false; }
		*field.value = value.GetFloat();
	}
	layout = candidate;
	return true;
}
