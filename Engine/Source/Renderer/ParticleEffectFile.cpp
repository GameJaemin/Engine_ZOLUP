#include "Renderer/ParticleEffectFile.h"

#include "Core/FileHelper.h"
#include "Core/Log.h"
#include "Scene/SnapshotJson.h"

#include "rapidjson/document.h"
#include "rapidjson/error/en.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace
{
	void LogFailure(std::string_view pathText, std::string_view reason)
	{
		Log::Write(LogLevel::Error, "ParticleEffect", std::format("{}: {}", pathText, reason));
	}

	/** float로 나타낼 수 있는 유한한 숫자면 그 값을, 아니면 nullopt를 반환한다. 범위는 FindInvalidParticleField가 본다. */
	std::optional<float> ReadFloat(const rapidjson::Value& value)
	{
		if (!value.IsNumber()) { return std::nullopt; }

		const double number = value.GetDouble();
		if (!std::isfinite(number) || std::abs(number) > std::numeric_limits<float>::max()) { return std::nullopt; }
		return static_cast<float>(number);
	}

	/** 숫자 3개로 된 배열이면 Vector3를, 아니면 nullopt를 반환한다. */
	std::optional<Vector3> ReadVector3(const rapidjson::Value& value)
	{
		if (!value.IsArray() || value.Size() != 3) { return std::nullopt; }

		const std::optional<float> x = ReadFloat(value[0]);
		const std::optional<float> y = ReadFloat(value[1]);
		const std::optional<float> z = ReadFloat(value[2]);
		if (!x.has_value() || !y.has_value() || !z.has_value()) { return std::nullopt; }
		return Vector3{ *x, *y, *z };
	}

	/** int 범위의 정수면 그 값을, 아니면 nullopt를 반환한다. */
	std::optional<int> ReadInt(const rapidjson::Value& value)
	{
		if (!value.IsInt()) { return std::nullopt; }
		return value.GetInt();
	}

	std::optional<bool> ReadBool(const rapidjson::Value& value)
	{
		if (!value.IsBool()) { return std::nullopt; }
		return value.GetBool();
	}

	std::optional<ParticleEmitShape> ReadShape(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Cone") { return ParticleEmitShape::Cone; }
		if (text == "Sphere") { return ParticleEmitShape::Sphere; }
		if (text == "Box") { return ParticleEmitShape::Box; }
		return std::nullopt;
	}

	std::optional<ParticleBlendMode> ReadBlendMode(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Additive") { return ParticleBlendMode::Additive; }
		if (text == "Lit") { return ParticleBlendMode::Lit; }
		return std::nullopt;
	}

	std::optional<ParticleRenderMode> ReadRenderMode(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Billboard") { return ParticleRenderMode::Billboard; }
		if (text == "StretchedBillboard") { return ParticleRenderMode::StretchedBillboard; }
		return std::nullopt;
	}

	std::optional<ParticleEmitMode> ReadEmitMode(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Continuous") { return ParticleEmitMode::Continuous; }
		if (text == "Burst") { return ParticleEmitMode::Burst; }
		if (text == "Pulse") { return ParticleEmitMode::Pulse; }
		return std::nullopt;
	}

	std::optional<ParticleLoopBehavior> ReadLoopBehavior(const rapidjson::Value& value)
	{
		if (!value.IsString()) { return std::nullopt; }

		const std::string_view text(value.GetString(), value.GetStringLength());
		if (text == "Infinite") { return ParticleLoopBehavior::Infinite; }
		if (text == "Once") { return ParticleLoopBehavior::Once; }
		return std::nullopt;
	}

	/** 비어 있지 않은 문자열이면 경로를, null이면 경로 없음을 담아 반환한다. 다른 값이면 nullopt를 반환한다. */
	std::optional<std::optional<std::string>> ReadTexturePath(const rapidjson::Value& value)
	{
		if (value.IsNull()) { return std::optional<std::string>(); }
		if (!value.IsString() || value.GetStringLength() == 0) { return std::nullopt; }
		return std::optional<std::string>(std::string(value.GetString(), value.GetStringLength()));
	}

	const char* GetShapeName(ParticleEmitShape shape)
	{
		switch (shape)
		{
		case ParticleEmitShape::Sphere: return "Sphere";
		case ParticleEmitShape::Box: return "Box";
		default: return "Cone";
		}
	}

	const char* GetEmitModeName(ParticleEmitMode emitMode)
	{
		switch (emitMode)
		{
		case ParticleEmitMode::Burst: return "Burst";
		case ParticleEmitMode::Pulse: return "Pulse";
		default: return "Continuous";
		}
	}

	/** 읽은 값을 target에 넣는다. 값이 없으면(잘못된 값) false를 반환한다. */
	template <typename T>
	bool Assign(T& target, const std::optional<T>& value)
	{
		if (!value.has_value()) { return false; }
		target = *value;
		return true;
	}
}

bool ReadParticleEffectFile(const std::filesystem::path& absolutePath, ParticleSettings& outSettings)
{
	const std::string pathText = PathToText(absolutePath);

	std::vector<std::byte> bytes;
	if (!FileHelper::ReadAllBytes(absolutePath, bytes))
	{
		LogFailure(pathText, "could not read particle effect file");
		return false;
	}

	// RapidJSON이 원시 NUL 바이트를 입력 끝으로 처리할 수 있다.
	if (bytes.empty() || std::ranges::find(bytes, std::byte{ 0 }) != bytes.end())
	{
		LogFailure(pathText, "file is empty or contains a raw NUL byte");
		return false;
	}

	rapidjson::Document document;
	document.Parse<rapidjson::kParseValidateEncodingFlag>(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	if (document.HasParseError())
	{
		LogFailure(pathText, std::format("invalid JSON at byte {}: {}", document.GetErrorOffset(), rapidjson::GetParseError_En(document.GetParseError())));
		return false;
	}
	if (!document.IsObject())
	{
		LogFailure(pathText, "JSON root must be an object");
		return false;
	}

	// 사람이 고칠 수 있는 고정 형식이라 오타를 조용히 넘기지 않도록 모르는 항목과 반복은 실패로 둔다.
	ParticleSettings settings;
	std::optional<int> fixedBurstCount;
	std::unordered_set<std::string_view> seenNames;
	for (const auto& member : document.GetObject())
	{
		const std::string_view name(member.name.GetString(), member.name.GetStringLength());
		const rapidjson::Value& value = member.value;

		if (!seenNames.insert(name).second)
		{
			LogFailure(pathText, std::format("'{}' appears more than once", name));
			return false;
		}

		bool assigned = false;
		if (name == "maxParticles") { assigned = Assign(settings.maxParticles, ReadInt(value)); }
		else if (name == "shape") { assigned = Assign(settings.shape, ReadShape(value)); }
		else if (name == "coneAngle") { assigned = Assign(settings.coneAngleDegrees, ReadFloat(value)); }
		else if (name == "shapeSize") { assigned = Assign(settings.shapeSize, ReadVector3(value)); }
		else if (name == "speedMin") { assigned = Assign(settings.speedMin, ReadFloat(value)); }
		else if (name == "speedMax") { assigned = Assign(settings.speedMax, ReadFloat(value)); }
		else if (name == "lifeMin") { assigned = Assign(settings.lifeMin, ReadFloat(value)); }
		else if (name == "lifeMax") { assigned = Assign(settings.lifeMax, ReadFloat(value)); }
		else if (name == "acceleration") { assigned = Assign(settings.acceleration, ReadVector3(value)); }
		else if (name == "drag") { assigned = Assign(settings.drag, ReadFloat(value)); }
		else if (name == "horizontalTurbulenceAcceleration") { assigned = Assign(settings.horizontalTurbulenceAcceleration, ReadFloat(value)); }
		else if (name == "sizeMin") { assigned = Assign(settings.sizeMin, ReadFloat(value)); }
		else if (name == "sizeMax") { assigned = Assign(settings.sizeMax, ReadFloat(value)); }
		else if (name == "sizeEnd") { assigned = Assign(settings.sizeEnd, ReadFloat(value)); }
		else if (name == "sizeGrowDuration") { assigned = Assign(settings.sizeGrowDuration, ReadFloat(value)); }
		else if (name == "startColor") { assigned = Assign(settings.startColor, ReadVector3(value)); }
		else if (name == "endColor") { assigned = Assign(settings.endColor, ReadVector3(value)); }
		else if (name == "brightness") { assigned = Assign(settings.brightness, ReadFloat(value)); }
		else if (name == "brightnessScaleMin") { assigned = Assign(settings.brightnessScaleMin, ReadFloat(value)); }
		else if (name == "brightnessScaleMax") { assigned = Assign(settings.brightnessScaleMax, ReadFloat(value)); }
		else if (name == "blendMode") { assigned = Assign(settings.blendMode, ReadBlendMode(value)); }
		else if (name == "renderMode") { assigned = Assign(settings.renderMode, ReadRenderMode(value)); }
		else if (name == "streakSpeedScaleMin") { assigned = Assign(settings.streakSpeedScaleMin, ReadFloat(value)); }
		else if (name == "streakSpeedScaleMax") { assigned = Assign(settings.streakSpeedScaleMax, ReadFloat(value)); }
		else if (name == "streakTaperStart") { assigned = Assign(settings.streakTaperStart, ReadFloat(value)); }
		else if (name == "streakRevealDuration") { assigned = Assign(settings.streakRevealDuration, ReadFloat(value)); }
		else if (name == "emitMode") { assigned = Assign(settings.emitMode, ReadEmitMode(value)); }
		else if (name == "loopBehavior") { assigned = Assign(settings.loopBehavior, ReadLoopBehavior(value)); }
		else if (name == "burstCount") { fixedBurstCount = ReadInt(value); assigned = fixedBurstCount.has_value(); }
		else if (name == "burstCountMin") { assigned = Assign(settings.burstCountMin, ReadInt(value)); }
		else if (name == "burstCountMax") { assigned = Assign(settings.burstCountMax, ReadInt(value)); }
		else if (name == "burstIntervalMin") { assigned = Assign(settings.burstIntervalMin, ReadFloat(value)); }
		else if (name == "burstIntervalMax") { assigned = Assign(settings.burstIntervalMax, ReadFloat(value)); }
		else if (name == "strongBurstCount") { assigned = Assign(settings.strongBurstCount, ReadInt(value)); }
		else if (name == "linkedBurstCount") { assigned = Assign(settings.linkedBurstCount, ReadInt(value)); }
		else if (name == "linkedStrongBurstCount") { assigned = Assign(settings.linkedStrongBurstCount, ReadInt(value)); }
		else if (name == "linkedBurstBrightness") { assigned = Assign(settings.linkedBurstBrightness, ReadFloat(value)); }
		else if (name == "burstPointSeparation") { assigned = Assign(settings.burstPointSeparation, ReadFloat(value)); }
		else if (name == "burstWaveCount") { assigned = Assign(settings.burstWaveCount, ReadInt(value)); }
		else if (name == "burstWaveIntervalMin") { assigned = Assign(settings.burstWaveIntervalMin, ReadFloat(value)); }
		else if (name == "burstWaveIntervalMax") { assigned = Assign(settings.burstWaveIntervalMax, ReadFloat(value)); }
		else if (name == "burstWaveSpread") { assigned = Assign(settings.burstWaveSpread, ReadFloat(value)); }
		else if (name == "burstHorizontalSpeedMax") { assigned = Assign(settings.burstHorizontalSpeedMax, ReadFloat(value)); }
		else if (name == "burstFollowEmitterUntilBirth") { assigned = Assign(settings.burstFollowEmitterUntilBirth, ReadBool(value)); }
		else if (name == "burstStratifySpeedLife") { assigned = Assign(settings.burstStratifySpeedLife, ReadBool(value)); }
		else if (name == "pulseDuration") { assigned = Assign(settings.pulseDuration, ReadFloat(value)); }
		else if (name == "pulseIdleSize") { assigned = Assign(settings.pulseIdleSize, ReadFloat(value)); }
		else if (name == "pulseIdleBrightness") { assigned = Assign(settings.pulseIdleBrightness, ReadFloat(value)); }
		else if (name == "pulseStrongSize") { assigned = Assign(settings.pulseStrongSize, ReadFloat(value)); }
		else if (name == "pulseAtlasFramesPerSecond") { assigned = Assign(settings.pulseAtlasFramesPerSecond, ReadFloat(value)); }
		else if (name == "flashColor") { assigned = Assign(settings.flashColor, ReadVector3(value)); }
		else if (name == "flashIntensity") { assigned = Assign(settings.flashIntensity, ReadFloat(value)); }
		else if (name == "flashRange") { assigned = Assign(settings.flashRange, ReadFloat(value)); }
		else if (name == "flashDuration") { assigned = Assign(settings.flashDuration, ReadFloat(value)); }
		else if (name == "strongFlashMultiplier") { assigned = Assign(settings.strongFlashMultiplier, ReadFloat(value)); }
		else if (name == "texture") { assigned = Assign(settings.texturePath, ReadTexturePath(value)); }
		else if (name == "atlasColumns") { assigned = Assign(settings.atlasColumns, ReadInt(value)); }
		else if (name == "atlasRows") { assigned = Assign(settings.atlasRows, ReadInt(value)); }
		else if (name == "burstShuffleAtlas") { assigned = Assign(settings.burstShuffleAtlas, ReadBool(value)); }
		else
		{
			LogFailure(pathText, std::format("unknown member '{}'", name));
			return false;
		}

		if (!assigned)
		{
			LogFailure(pathText, std::format("'{}' has a value of the wrong type", name));
			return false;
		}
	}

	const bool hasMin = seenNames.contains("burstCountMin");
	const bool hasMax = seenNames.contains("burstCountMax");
	if (hasMin != hasMax || (fixedBurstCount.has_value() && hasMin))
	{
		LogFailure(pathText, "use either burstCount or both burstCountMin and burstCountMax");
		return false;
	}
	if (fixedBurstCount.has_value()) { settings.burstCountMin = settings.burstCountMax = *fixedBurstCount; }
	if (const std::optional<std::string_view> invalidField = FindInvalidParticleField(settings))
	{
		LogFailure(pathText, std::format("'{}' is out of range", *invalidField));
		return false;
	}

	outSettings = settings;
	return true;
}

bool WriteParticleEffectFile(const std::filesystem::path& absolutePath, const ParticleSettings& settings)
{
	rapidjson::Document document(rapidjson::kObjectType);
	rapidjson::Document::AllocatorType& allocator = document.GetAllocator();

	// 읽는 쪽과 같은 이름으로 ParticleSettings의 선언 순서대로 쓴다.
	const auto addFloat = [&document, &allocator](const char* name, float value)
	{
		document.AddMember(rapidjson::StringRef(name), rapidjson::Value(ToJsonNumber(value)), allocator);
	};
	const auto addVector3 = [&document, &allocator](const char* name, const Vector3& value)
	{
		rapidjson::Value array(rapidjson::kArrayType);
		array.PushBack(ToJsonNumber(value.x), allocator).PushBack(ToJsonNumber(value.y), allocator).PushBack(ToJsonNumber(value.z), allocator);
		document.AddMember(rapidjson::StringRef(name), array, allocator);
	};

	// 기본값이면 쓰지 않는 항목의 기본값은 ParticleSettings 선언 하나에서 가져온다.
	const ParticleSettings defaults;

	document.AddMember("maxParticles", settings.maxParticles, allocator);
	document.AddMember("shape", rapidjson::StringRef(GetShapeName(settings.shape)), allocator);
	addFloat("coneAngle", settings.coneAngleDegrees);
	addVector3("shapeSize", settings.shapeSize);
	addFloat("speedMin", settings.speedMin);
	addFloat("speedMax", settings.speedMax);
	addFloat("lifeMin", settings.lifeMin);
	addFloat("lifeMax", settings.lifeMax);
	addFloat("sizeMin", settings.sizeMin);
	addFloat("sizeMax", settings.sizeMax);
	addFloat("sizeEnd", settings.sizeEnd);
	if (settings.sizeGrowDuration != defaults.sizeGrowDuration) { addFloat("sizeGrowDuration", settings.sizeGrowDuration); }
	addVector3("acceleration", settings.acceleration);
	addFloat("drag", settings.drag);
	if (settings.horizontalTurbulenceAcceleration != defaults.horizontalTurbulenceAcceleration) { addFloat("horizontalTurbulenceAcceleration", settings.horizontalTurbulenceAcceleration); }
	addVector3("startColor", settings.startColor);
	addVector3("endColor", settings.endColor);
	addFloat("brightness", settings.brightness);
	if (settings.brightnessScaleMin != defaults.brightnessScaleMin) { addFloat("brightnessScaleMin", settings.brightnessScaleMin); }
	if (settings.brightnessScaleMax != defaults.brightnessScaleMax) { addFloat("brightnessScaleMax", settings.brightnessScaleMax); }
	document.AddMember("blendMode", rapidjson::StringRef(settings.blendMode == ParticleBlendMode::Lit ? "Lit" : "Additive"), allocator);
	if (settings.renderMode != defaults.renderMode) { document.AddMember("renderMode", rapidjson::StringRef(settings.renderMode == ParticleRenderMode::StretchedBillboard ? "StretchedBillboard" : "Billboard"), allocator); }
	if (settings.streakSpeedScaleMin != defaults.streakSpeedScaleMin) { addFloat("streakSpeedScaleMin", settings.streakSpeedScaleMin); }
	if (settings.streakSpeedScaleMax != defaults.streakSpeedScaleMax) { addFloat("streakSpeedScaleMax", settings.streakSpeedScaleMax); }
	if (settings.streakTaperStart != defaults.streakTaperStart) { addFloat("streakTaperStart", settings.streakTaperStart); }
	if (settings.streakRevealDuration != defaults.streakRevealDuration) { addFloat("streakRevealDuration", settings.streakRevealDuration); }
	document.AddMember("emitMode", rapidjson::StringRef(GetEmitModeName(settings.emitMode)), allocator);
	if (settings.loopBehavior != defaults.loopBehavior) { document.AddMember("loopBehavior", rapidjson::StringRef(settings.loopBehavior == ParticleLoopBehavior::Once ? "Once" : "Infinite"), allocator); }
	if (settings.burstCountMin == settings.burstCountMax)
	{
		document.AddMember("burstCount", settings.burstCountMin, allocator);
	}
	else
	{
		document.AddMember("burstCountMin", settings.burstCountMin, allocator);
		document.AddMember("burstCountMax", settings.burstCountMax, allocator);
	}
	addFloat("burstIntervalMin", settings.burstIntervalMin);
	addFloat("burstIntervalMax", settings.burstIntervalMax);
	// 이 기능을 쓰지 않는 기존 파일이 다시 저장으로 바뀌지 않도록 기본값이면 쓰지 않는다.
	if (settings.strongBurstCount != 0) { document.AddMember("strongBurstCount", settings.strongBurstCount, allocator); }
	if (settings.linkedBurstCount != 0) { document.AddMember("linkedBurstCount", settings.linkedBurstCount, allocator); }
	if (settings.linkedStrongBurstCount != 0) { document.AddMember("linkedStrongBurstCount", settings.linkedStrongBurstCount, allocator); }
	if (settings.linkedBurstBrightness != defaults.linkedBurstBrightness) { addFloat("linkedBurstBrightness", settings.linkedBurstBrightness); }
	if (settings.burstPointSeparation != 0.0f) { addFloat("burstPointSeparation", settings.burstPointSeparation); }
	if (settings.burstWaveCount != defaults.burstWaveCount) { document.AddMember("burstWaveCount", settings.burstWaveCount, allocator); }
	if (settings.burstWaveIntervalMin != defaults.burstWaveIntervalMin) { addFloat("burstWaveIntervalMin", settings.burstWaveIntervalMin); }
	if (settings.burstWaveIntervalMax != defaults.burstWaveIntervalMax) { addFloat("burstWaveIntervalMax", settings.burstWaveIntervalMax); }
	if (settings.burstWaveSpread != defaults.burstWaveSpread) { addFloat("burstWaveSpread", settings.burstWaveSpread); }
	if (settings.burstHorizontalSpeedMax != defaults.burstHorizontalSpeedMax) { addFloat("burstHorizontalSpeedMax", settings.burstHorizontalSpeedMax); }
	if (settings.burstFollowEmitterUntilBirth != defaults.burstFollowEmitterUntilBirth) { document.AddMember("burstFollowEmitterUntilBirth", settings.burstFollowEmitterUntilBirth, allocator); }
	if (settings.burstStratifySpeedLife != defaults.burstStratifySpeedLife) { document.AddMember("burstStratifySpeedLife", settings.burstStratifySpeedLife, allocator); }
	if (settings.pulseDuration != defaults.pulseDuration) { addFloat("pulseDuration", settings.pulseDuration); }
	if (settings.pulseIdleSize != defaults.pulseIdleSize) { addFloat("pulseIdleSize", settings.pulseIdleSize); }
	if (settings.pulseIdleBrightness != defaults.pulseIdleBrightness) { addFloat("pulseIdleBrightness", settings.pulseIdleBrightness); }
	if (settings.pulseStrongSize != defaults.pulseStrongSize) { addFloat("pulseStrongSize", settings.pulseStrongSize); }
	if (settings.pulseAtlasFramesPerSecond != defaults.pulseAtlasFramesPerSecond) { addFloat("pulseAtlasFramesPerSecond", settings.pulseAtlasFramesPerSecond); }
	addVector3("flashColor", settings.flashColor);
	addFloat("flashIntensity", settings.flashIntensity);
	addFloat("flashRange", settings.flashRange);
	addFloat("flashDuration", settings.flashDuration);
	if (settings.strongFlashMultiplier != 1.0f) { addFloat("strongFlashMultiplier", settings.strongFlashMultiplier); }
	// 텍스처가 없어도 null로 써서 파일만 보고 항목을 알 수 있게 한다.
	rapidjson::Value texture;
	if (settings.texturePath.has_value()) { texture.SetString(settings.texturePath->c_str(), static_cast<rapidjson::SizeType>(settings.texturePath->size()), allocator); }
	document.AddMember("texture", texture, allocator);
	if (settings.atlasColumns != defaults.atlasColumns) { document.AddMember("atlasColumns", settings.atlasColumns, allocator); }
	if (settings.atlasRows != defaults.atlasRows) { document.AddMember("atlasRows", settings.atlasRows, allocator); }
	if (settings.burstShuffleAtlas != defaults.burstShuffleAtlas) { document.AddMember("burstShuffleAtlas", settings.burstShuffleAtlas, allocator); }

	// 실패 이유는 WriteJsonFile이 남긴다.
	return WriteJsonFile(absolutePath, document, PathToText(absolutePath));
}
