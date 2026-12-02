#include "PrototypeTypes.h"
#include "EscapeScenario.h"

#include "Core/Log.h"
#include "Paths.h"

#include <rapidjson/document.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <Windows.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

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
	if (document.HasMember("sceneFile"))
	{
		const auto& value = document["sceneFile"];
		if (!value.IsString()) { return false; }
		candidate.sceneFile.assign(value.GetString(), value.GetStringLength());
		if (candidate.sceneFile.size() > 160 || !candidate.sceneFile.ends_with(".scene.json")
			|| candidate.sceneFile.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-. ") != std::string::npos
			|| candidate.sceneFile.find("..") != std::string::npos) { return false; }
	}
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
	struct ConfigField { const char* name; float* value; float minimum; float maximum; };
	const ConfigField fields[]{
		{ "maxSpeed", &candidate.maxSpeed, 1.0f, 2000.0f },
		{ "minimumWalkSpeed", &candidate.minimumWalkSpeed, 1.0f, 2000.0f },
		{ "dollStrideLength", &candidate.dollStrideLength, 60.0f, 300.0f },
		{ "dollStepSwing", &candidate.dollStepSwing, 0.0f, 50.0f },
		{ "dollBodyBob", &candidate.dollBodyBob, 0.0f, 6.0f },
		{ "dollTurnLean", &candidate.dollTurnLean, 0.0f, 15.0f },
		{ "accelerationTime", &candidate.accelerationTime, 0.1f, 20.0f },
		{ "rhythmWindow", &candidate.rhythmWindow, 0.1f, 3.0f },
		{ "fastInterval", &candidate.fastInterval, 0.05f, 1.0f },
		{ "momentumDecay", &candidate.momentumDecay, 0.01f, 10.0f },
		{ "playerRadius", &candidate.playerRadius, 5.0f, 50.0f },
		{ "playerHeight", &candidate.playerHeight, 60.0f, 150.0f },
		{ "fallenTime", &candidate.fallenTime, 0.1f, 10.0f },
		{ "stumbleTime", &candidate.stumbleTime, 0.01f, 3.0f },
		{ "stumbleMashSpeed", &candidate.stumbleMashSpeed, 1.0f, 680.0f },
		{ "gripRecoverRate", &candidate.gripRecoverRate, 0.0f, 60.0f },
		{ "lureDistance", &candidate.lureDistance, 1.0f, 4000.0f },
		{ "lureDuration", &candidate.lureDuration, 0.1f, 30.0f },
		{ "approachRoarDistance", &candidate.approachRoarDistance, 0.0f, 3000.0f },
		{ "heartRest", &candidate.heartRest, 1.0f, 300.0f },
		{ "heartAudible", &candidate.heartAudible, 1.0f, 300.0f },
		{ "heartRunPeak", &candidate.heartRunPeak, 1.0f, 300.0f },
		{ "heartMaximum", &candidate.heartMaximum, 1.0f, 300.0f },
		{ "heartFearRadius", &candidate.heartFearRadius, 1.0f, 10000.0f },
		{ "heartFearRise", &candidate.heartFearRise, 0.0f, 100.0f },
		{ "heartHideDrop", &candidate.heartHideDrop, 0.0f, 100.0f },
		{ "heartIdleDrop", &candidate.heartIdleDrop, 0.0f, 100.0f },
		{ "footRadiusMinimum", &candidate.footRadiusMinimum, 0.0f, 10000.0f },
		{ "footRadiusMaximum", &candidate.footRadiusMaximum, 0.0f, 10000.0f },
		{ "heartRadiusMinimum", &candidate.heartRadiusMinimum, 0.0f, 10000.0f },
		{ "heartRadiusMaximum", &candidate.heartRadiusMaximum, 0.0f, 10000.0f },
		{ "soundCurveExponent", &candidate.soundCurveExponent, 0.1f, 8.0f },
		{ "ladderStep", &candidate.ladderStep, 1.0f, 100.0f },
		{ "ladderSlip", &candidate.ladderSlip, 1.0f, 300.0f },
		{ "ladderNoiseCount", &candidate.ladderNoiseCount, 1.0f, 100.0f },
		{ "hangDuration", &candidate.hangDuration, 0.1f, 60.0f },
		{ "crawlSpeed", &candidate.crawlSpeed, 1.0f, 300.0f },
		{ "patrolSpeed", &candidate.patrolSpeed, 1.0f, 1000.0f },
		{ "chaseSpeed", &candidate.chaseSpeed, 1.0f, 1500.0f },
		{ "suspiciousSpeed", &candidate.suspiciousSpeed, 1.0f, 1500.0f },
		{ "monsterAcceleration", &candidate.monsterAcceleration, 50.0f, 5000.0f },
		{ "monsterBraking", &candidate.monsterBraking, 50.0f, 5000.0f },
		{ "monsterTurnRate", &candidate.monsterTurnRate, 30.0f, 720.0f },
		{ "monsterTurnAcceleration", &candidate.monsterTurnAcceleration, 60.0f, 4000.0f },
		{ "monsterLookAhead", &candidate.monsterLookAhead, 50.0f, 400.0f },
		{ "monsterVisualYawOffset", &candidate.monsterVisualYawOffset, -180.0f, 180.0f },
		{ "catchDistance", &candidate.catchDistance, 1.0f, 300.0f },
		{ "calmTime", &candidate.calmTime, 0.1f, 20.0f },
		{ "hideSuspicionRadius", &candidate.hideSuspicionRadius, 100.0f, 600.0f },
		{ "hideSuspicionTime", &candidate.hideSuspicionTime, 0.1f, 20.0f },
		{ "searchTimeout", &candidate.searchTimeout, 0.1f, 30.0f },
		{ "smashTime", &candidate.smashTime, 0.1f, 10.0f },
		{ "roarTime", &candidate.roarTime, 0.1f, 10.0f },
		{ "listenTime", &candidate.listenTime, 0.1f, 10.0f },
		{ "lookTime", &candidate.lookTime, 0.1f, 10.0f },
		{ "patrolWait", &candidate.patrolWait, 0.1f, 10.0f },
		{ "hideExitTime", &candidate.hideExitTime, 0.1f, 5.0f },
		{ "wrongSoundRadius", &candidate.wrongSoundRadius, 100.0f, 10000.0f },
		{ "chaseStartDistance", &candidate.chaseStartDistance, 100.0f, 5000.0f },
		{ "mouseSensitivity", &candidate.mouseSensitivity, 0.01f, 1.0f },
		{ "cameraDistance", &candidate.cameraDistance, 100.0f, 1200.0f },
		{ "runningCameraDistance", &candidate.runningCameraDistance, 100.0f, 1400.0f },
		{ "cameraFov", &candidate.cameraFov, 35.0f, 110.0f },
		{ "runningCameraFov", &candidate.runningCameraFov, 35.0f, 120.0f },
		{ "cameraFollow", &candidate.cameraFollow, 1.0f, 60.0f },
		{ "cameraLookResponse", &candidate.cameraLookResponse, 1.0f, 100.0f },
		{ "rearWidth", &candidate.rearWidth, 64.0f, 2048.0f },
		{ "rearHeight", &candidate.rearHeight, 64.0f, 2048.0f },
		{ "rearSaturation", &candidate.rearSaturation, 0.0f, 2.0f },
		{ "rearGrain", &candidate.rearGrain, 0.0f, 1.0f },
		{ "rearHold", &candidate.rearHold, 0.0f, 30.0f },
		{ "rearFarDistance", &candidate.rearFarDistance, 100.0f, 5000.0f },
		{ "rearNearDistance", &candidate.rearNearDistance, 50.0f, 3000.0f },
		{ "rearCameraDistance", &candidate.rearCameraDistance, 50.0f, 1500.0f },
		{ "rearClosestDistance", &candidate.rearClosestDistance, 50.0f, 1500.0f },
		{ "rearCameraHeight", &candidate.rearCameraHeight, 0.0f, 400.0f },
		{ "rearAimHeight", &candidate.rearAimHeight, 0.0f, 300.0f },
		{ "rearHalfWidth", &candidate.rearHalfWidth, 10.0f, 600.0f },
		{ "rearHalfHeight", &candidate.rearHalfHeight, 10.0f, 600.0f },
		{ "rearCloseFill", &candidate.rearCloseFill, 0.1f, 1.0f },
		{ "rearFollow", &candidate.rearFollow, 1.0f, 60.0f },
		{ "lampDarkRadius", &candidate.lampDarkRadius, 50.0f, 5000.0f },
		{ "lampFlickerTime", &candidate.lampFlickerTime, 0.05f, 5.0f },
		{ "lampIntensity", &candidate.lampIntensity, 0.0f, 20.0f },
		{ "ambientIntensity", &candidate.ambientIntensity, 0.0f, 2.0f },
		{ "directionalIntensity", &candidate.directionalIntensity, 0.0f, 5.0f },
		{ "lampRange", &candidate.lampRange, 100.0f, 4000.0f },
		{ "propDropHeight", &candidate.propDropHeight, 150.0f, 500.0f },
		{ "caughtDuration", &candidate.caughtDuration, 1.0f, 2.0f },
		{ "caughtFaceHeight", &candidate.caughtFaceHeight, 100.0f, 400.0f },
		{ "caughtCameraDistance", &candidate.caughtCameraDistance, 60.0f, 250.0f },
		{ "caughtFov", &candidate.caughtFov, 35.0f, 100.0f },
		{ "caughtTentacleDistance", &candidate.caughtTentacleDistance, 300.0f, 1000.0f },
		{ "caughtTentacleMinimumDistance", &candidate.caughtTentacleMinimumDistance, 300.0f, 1000.0f },
		{ "caughtTentacleAimHeight", &candidate.caughtTentacleAimHeight, 100.0f, 300.0f },
		{ "caughtTentacleFov", &candidate.caughtTentacleFov, 35.0f, 100.0f },
		{ "caughtShakeStrength", &candidate.caughtShakeStrength, 0.0f, 16.0f },
		{ "caughtShakeAngle", &candidate.caughtShakeAngle, 0.0f, 9.0f },
		{ "caughtFadeStart", &candidate.caughtFadeStart, 0.1f, 1.8f },
		{ "caughtFadeTime", &candidate.caughtFadeTime, 0.1f, 1.0f }
	};
	for (const ConfigField& field : fields)
	{
		if (!document.HasMember(field.name)) { continue; }
		const rapidjson::Value& value = document[field.name];
		if (!value.IsNumber()) { return false; }
		const float number = value.GetFloat();
		if (!std::isfinite(number) || number < field.minimum || number > field.maximum) { return false; }
		*field.value = number;
	}
	if (candidate.minimumWalkSpeed > candidate.maxSpeed) { return false; }
	if (candidate.caughtTentacleMinimumDistance > candidate.caughtTentacleDistance) { return false; }
	if(document.HasMember("linkCalmToHideSuspicion"))
	{
		if(!document["linkCalmToHideSuspicion"].IsBool()) {return false;}
		candidate.linkCalmToHideSuspicion=document["linkCalmToHideSuspicion"].GetBool();
	}
	if(candidate.linkCalmToHideSuspicion) {candidate.calmTime=candidate.hideSuspicionTime;}
	if(!(candidate.heartRest<candidate.heartAudible&&candidate.heartAudible<=candidate.heartRunPeak&&candidate.heartRunPeak<candidate.heartMaximum)
		||candidate.footRadiusMinimum>candidate.footRadiusMaximum||candidate.heartRadiusMinimum>candidate.heartRadiusMaximum||std::floor(candidate.ladderNoiseCount)!=candidate.ladderNoiseCount) {return false;}
	if (candidate.fastInterval >= candidate.rhythmWindow || candidate.playerHeight < candidate.playerRadius * 2.0f) { return false; }
	if (candidate.rearNearDistance >= candidate.rearFarDistance || candidate.rearClosestDistance > candidate.rearCameraDistance) { return false; }
	if (std::floor(candidate.rearWidth) != candidate.rearWidth || std::floor(candidate.rearHeight) != candidate.rearHeight) { return false; }
	if (candidate.caughtFadeStart + candidate.caughtFadeTime + 0.1f > candidate.caughtDuration) { return false; }
	config = candidate;
	Log::Write(LogLevel::Info, "BabyDoll", "Loaded prototype tuning");
	return true;
}

bool SavePrototypePlayTuning(const PrototypeConfig& config)
{
	std::filesystem::path path;
	if (!Paths::GetAbsolutePath("Game/Content/BabyDoll/Config/Prototype.json", path)) { return false; }
	std::ifstream file(path);
	const std::string json((std::istreambuf_iterator<char>(file)), {});
	file.close();
	rapidjson::Document document;
	if (document.Parse(json.c_str()).HasParseError() || !document.IsObject()) { return false; }
	const std::pair<const char*, float> fields[]{
		{"stumbleTime", config.stumbleTime}, {"stumbleMashSpeed", config.stumbleMashSpeed},
		{"gripRecoverRate", config.gripRecoverRate}, {"lureDistance", config.lureDistance},
		{"lureDuration", config.lureDuration}, {"approachRoarDistance", config.approachRoarDistance}};
	for (const auto& [key, value] : fields)
	{
		if (!std::isfinite(value)) { return false; }
		const auto field = document.FindMember(key);
		if (field != document.MemberEnd()) { field->value.SetFloat(value); }
		else { document.AddMember(rapidjson::Value(key, document.GetAllocator()), rapidjson::Value(value), document.GetAllocator()); }
	}
	rapidjson::StringBuffer buffer;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
	if (!document.Accept(writer)) { return false; }
	const std::filesystem::path temporary = path.wstring() + L".tmp";
	std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
	output.write(buffer.GetString(), buffer.GetSize());
	output.put('\n');
	output.close();
	return output && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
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
