#include "Renderer/ParticleSettingsFields.h"

#include "Core/Log.h"

#include <algorithm>
#include <cassert>
#include <cfloat>
#include <format>
#include <string_view>
#include <type_traits>
#include <utility>

namespace
{
	// 열거형은 드롭다운(int)으로 편집한다. 값 0, 1, 2...가 열거형 순서와 같고, 목록 밖 값은 거부한다.
	template <auto Member>
	int GetEnumValue(const ParticleSettings& settings)
	{
		return static_cast<int>(settings.*Member);
	}

	template <auto Member, int Count>
	bool SetEnumValue(ParticleSettings& settings, int value)
	{
		if (value < 0 || value >= Count) { return false; }
		using Enum = std::remove_cvref_t<decltype(settings.*Member)>;
		settings.*Member = static_cast<Enum>(value);
		return true;
	}

	/** 멤버를 그대로 읽고 쓰는 속성을 만든다. 범위 검사는 편집한 뒤 FindInvalidParticleField가 한 번에 한다. */
	template <typename Value>
	FieldInfo<ParticleSettings> MakeMemberField(std::string_view name, Value ParticleSettings::* member, FieldDisplay display)
	{
		const auto setter = [member](ParticleSettings& settings, const Value& value) { settings.*member = value; };
		return MakeFieldInfo<ParticleSettings, ParticleSettings>(name, member, setter, std::move(display));
	}

	std::vector<FieldInfo<ParticleSettings>> MakeParticleSettingsFields()
	{
		const FieldCondition burstOnly{ "emitMode", { static_cast<int>(ParticleEmitMode::Burst) } };
		const FieldCondition coneOnly{ "shape", { static_cast<int>(ParticleEmitShape::Cone) } };
		const FieldCondition sphereOrBox{ "shape", { static_cast<int>(ParticleEmitShape::Sphere), static_cast<int>(ParticleEmitShape::Box) } };

		// 묶음 순서는 방출, 모양, 움직임, 수명과 크기, 색, 섬광, 그리는 방식이다. 그리는 방식은 Unity 파티클 모듈처럼 맨 끝에 둔다.
		std::vector<FieldInfo<ParticleSettings>> fields;
		fields.push_back(MakeFieldInfo<ParticleSettings, ParticleSettings>("emitMode", &GetEnumValue<&ParticleSettings::emitMode>, &SetEnumValue<&ParticleSettings::emitMode, 2>, { .enumNames = { "Continuous", "Burst" }, .category = "Emission" }));
		fields.push_back(MakeMemberField("maxParticles", &ParticleSettings::maxParticles, { .category = "Emission" }));
		fields.push_back(MakeMemberField("burstCountMin", &ParticleSettings::burstCountMin, { .category = "Emission", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("burstCountMax", &ParticleSettings::burstCountMax, { .category = "Emission", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("burstIntervalMin", &ParticleSettings::burstIntervalMin, { .displayName = "Burst Interval Min (s)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX, .category = "Emission", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("burstIntervalMax", &ParticleSettings::burstIntervalMax, { .displayName = "Burst Interval Max (s)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX, .category = "Emission", .visibleWhen = burstOnly }));
		// 세 값 모두 0이면 그 기능을 쓰지 않는다.
		fields.push_back(MakeMemberField("strongBurstCount", &ParticleSettings::strongBurstCount, { .minValue = 0.0f, .maxValue = static_cast<float>(MaxParticleCount), .category = "Emission", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("linkedBurstCount", &ParticleSettings::linkedBurstCount, { .minValue = 0.0f, .maxValue = static_cast<float>(MaxParticleCount), .category = "Emission", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("linkedStrongBurstCount", &ParticleSettings::linkedStrongBurstCount, { .minValue = 0.0f, .maxValue = static_cast<float>(MaxParticleCount), .category = "Emission", .visibleWhen = burstOnly }));

		fields.push_back(MakeFieldInfo<ParticleSettings, ParticleSettings>("shape", &GetEnumValue<&ParticleSettings::shape>, &SetEnumValue<&ParticleSettings::shape, 3>, { .enumNames = { "Cone", "Sphere", "Box" }, .category = "Shape" }));
		fields.push_back(MakeMemberField("coneAngle", &ParticleSettings::coneAngleDegrees, { .displayName = "Cone Angle (deg)", .dragSpeed = 0.5f, .minValue = 0.0f, .maxValue = 180.0f, .category = "Shape", .visibleWhen = coneOnly }));
		// Sphere는 x만 반지름으로 쓴다. 칸을 나누면 저장 형식이 바뀌어 세 칸을 그대로 둔다.
		fields.push_back(MakeMemberField("shapeSize", &ParticleSettings::shapeSize, { .displayName = "Shape Size (cm)", .dragSpeed = 1.0f, .category = "Shape", .visibleWhen = sphereOrBox }));

		fields.push_back(MakeMemberField("speedMin", &ParticleSettings::speedMin, { .displayName = "Speed Min (cm/s)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Velocity" }));
		fields.push_back(MakeMemberField("speedMax", &ParticleSettings::speedMax, { .displayName = "Speed Max (cm/s)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Velocity" }));
		fields.push_back(MakeMemberField("acceleration", &ParticleSettings::acceleration, { .displayName = "Acceleration (cm/s^2)", .dragSpeed = 1.0f, .category = "Velocity" }));
		fields.push_back(MakeMemberField("drag", &ParticleSettings::drag, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Velocity" }));

		fields.push_back(MakeMemberField("lifeMin", &ParticleSettings::lifeMin, { .displayName = "Life Min (s)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX, .category = "Lifetime and Size" }));
		fields.push_back(MakeMemberField("lifeMax", &ParticleSettings::lifeMax, { .displayName = "Life Max (s)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = FLT_MAX, .category = "Lifetime and Size" }));
		fields.push_back(MakeMemberField("sizeMin", &ParticleSettings::sizeMin, { .displayName = "Size Min (cm)", .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Lifetime and Size" }));
		fields.push_back(MakeMemberField("sizeMax", &ParticleSettings::sizeMax, { .displayName = "Size Max (cm)", .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Lifetime and Size" }));
		// 수명이 끝날 때의 크기 배율이다. 1이면 그대로다.
		fields.push_back(MakeMemberField("sizeEnd", &ParticleSettings::sizeEnd, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Lifetime and Size" }));

		fields.push_back(MakeMemberField("startColor", &ParticleSettings::startColor, { .isColor = true, .category = "Color" }));
		fields.push_back(MakeMemberField("endColor", &ParticleSettings::endColor, { .isColor = true, .category = "Color" }));
		fields.push_back(MakeMemberField("brightness", &ParticleSettings::brightness, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Color" }));

		// 섬광은 Burst 순간에만 켜지므로 Burst에서만 보인다.
		fields.push_back(MakeMemberField("flashColor", &ParticleSettings::flashColor, { .isColor = true, .category = "Flash", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("flashIntensity", &ParticleSettings::flashIntensity, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Flash", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("flashRange", &ParticleSettings::flashRange, { .displayName = "Flash Range (cm)", .dragSpeed = 1.0f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Flash", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("flashDuration", &ParticleSettings::flashDuration, { .displayName = "Flash Duration (s)", .dragSpeed = 0.005f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Flash", .visibleWhen = burstOnly }));
		fields.push_back(MakeMemberField("strongFlashMultiplier", &ParticleSettings::strongFlashMultiplier, { .dragSpeed = 0.05f, .minValue = 0.0f, .maxValue = FLT_MAX, .category = "Flash", .visibleWhen = burstOnly }));

		fields.push_back(MakeFieldInfo<ParticleSettings, ParticleSettings>("blendMode", &GetEnumValue<&ParticleSettings::blendMode>, &SetEnumValue<&ParticleSettings::blendMode, 2>, { .enumNames = { "Additive", "Lit" }, .category = "Rendering" }));

		// 고정된 코드의 실수이므로 처음 만들 때 드러나게 한다.
		for (const FieldInfo<ParticleSettings>& field : fields)
		{
			if (!field.display.visibleWhen.has_value()) { continue; }

			const auto found = std::ranges::find(fields, field.display.visibleWhen->field, &FieldInfo<ParticleSettings>::name);
			const FieldInfo<ParticleSettings>* target = found != fields.end() ? &*found : nullptr;
			if (IsValidFieldCondition(field, target)) { continue; }

			Log::Write(LogLevel::Error, "ParticleEffect", std::format("ParticleSettings.{}: visibleWhen must name another int or bool field and list at least one value", field.name));
			assert(false && "ParticleSettings field condition is invalid.");
		}
		return fields;
	}
}

const std::vector<FieldInfo<ParticleSettings>>& GetParticleSettingsFields()
{
	static const std::vector<FieldInfo<ParticleSettings>> fields = MakeParticleSettingsFields();
	return fields;
}
