#include "Renderer/FurMaterialFields.h"

#include "Core/Log.h"

#include <algorithm>
#include <cassert>
#include <cfloat>
#include <cmath>
#include <format>
#include <utility>

namespace
{
	/** 멤버를 그대로 읽고 쓰는 속성을 만든다. 범위 검사는 편집한 뒤 FindInvalidFurMaterialField가 한 번에 한다. */
	template <typename Value>
	FieldInfo<FurMaterialParameters> MakeMemberField(std::string_view name, Value FurMaterialParameters::* member, FieldDisplay display)
	{
		const auto setter = [member](FurMaterialParameters& fur, const Value& value) { fur.*member = value; };
		return MakeFieldInfo<FurMaterialParameters, FurMaterialParameters>(name, member, setter, std::move(display));
	}

	// 조명 방식은 드롭다운(int)으로 편집한다. 값 0, 1이 열거형 순서와 같고, 목록 밖 값은 거부한다.
	int GetLightingStyle(const FurMaterialParameters& fur)
	{
		return static_cast<int>(fur.lightingStyle);
	}

	bool SetLightingStyle(FurMaterialParameters& fur, int value)
	{
		if (value != static_cast<int>(FurLightingStyle::Lit) && value != static_cast<int>(FurLightingStyle::Toon)) { return false; }
		fur.lightingStyle = static_cast<FurLightingStyle>(value);
		return true;
	}

	// 그림자 범위도 드롭다운(int)으로 편집한다. 값 0, 1이 열거형 순서와 같고, 목록 밖 값은 거부한다.
	int GetShadowCast(const FurMaterialParameters& fur)
	{
		return static_cast<int>(fur.shadowCast);
	}

	bool SetShadowCast(FurMaterialParameters& fur, int value)
	{
		if (value != static_cast<int>(FurShadowCast::Full) && value != static_cast<int>(FurShadowCast::Body)) { return false; }
		fur.shadowCast = static_cast<FurShadowCast>(value);
		return true;
	}

	// 자기 그림자 범위도 같은 방식의 드롭다운이다.
	int GetSelfShadow(const FurMaterialParameters& fur)
	{
		return static_cast<int>(fur.selfShadow);
	}

	bool SetSelfShadow(FurMaterialParameters& fur, int value)
	{
		if (value != static_cast<int>(FurSelfShadow::Full) && value != static_cast<int>(FurSelfShadow::Body)) { return false; }
		fur.selfShadow = static_cast<FurSelfShadow>(value);
		return true;
	}

	std::vector<FieldInfo<FurMaterialParameters>> MakeFurMaterialFields()
	{
		using Fur = FurMaterialParameters;
		const FieldCondition litOnly{ "lightingStyle", { static_cast<int>(FurLightingStyle::Lit) } };
		const FieldCondition toonOnly{ "lightingStyle", { static_cast<int>(FurLightingStyle::Toon) } };
		// 털 겹을 그림자에 넣을 때만 자기 그림자에서 뺄 털이 있다.
		const FieldCondition fullCastOnly{ "shadowCast", { static_cast<int>(FurShadowCast::Full) } };

		// 묶음 순서와 드래그 범위는 FurViewer 편집 화면을 따랐다. 길이와 중력만 cm에 맞췄다.
		std::vector<FieldInfo<Fur>> fields;
		fields.push_back(MakeMemberField("length", &Fur::length, { .displayName = "Length (cm)", .dragSpeed = 0.01f, .minValue = 0.01f, .maxValue = 20.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("shellCount", &Fur::shellCount, { .dragSpeed = 0.2f, .minValue = 1.0f, .maxValue = static_cast<float>(MaxFurShellCount), .category = "Shape" }));
		fields.push_back(MakeMemberField("densityU", &Fur::densityU, { .dragSpeed = 1.0f, .minValue = 1.0f, .maxValue = 2000.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("densityV", &Fur::densityV, { .dragSpeed = 1.0f, .minValue = 1.0f, .maxValue = 2000.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("thickness", &Fur::thickness, { .dragSpeed = 0.01f, .minValue = 0.05f, .maxValue = 2.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("minLength", &Fur::minLength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("bendCurve", &Fur::bendCurve, { .dragSpeed = 0.01f, .minValue = 0.5f, .maxValue = 4.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("body", &Fur::body, { .dragSpeed = 0.01f, .minValue = 0.3f, .maxValue = 8.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("tipSharp", &Fur::tipSharp, { .dragSpeed = 0.01f, .minValue = 0.3f, .maxValue = 6.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("scatter", &Fur::scatter, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("fineDensity", &Fur::fineDensity, { .dragSpeed = 0.1f, .minValue = 1.0f, .maxValue = 32.0f, .category = "Shape" }));
		fields.push_back(MakeMemberField("fineVariation", &Fur::fineVariation, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Shape" }));

		fields.push_back(MakeMemberField("rootColor", &Fur::rootColor, { .isColor = true, .category = "Color" }));
		fields.push_back(MakeMemberField("tipColor", &Fur::tipColor, { .isColor = true, .category = "Color" }));
		fields.push_back(MakeMemberField("rootDarkness", &Fur::rootDarkness, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Color" }));
		fields.push_back(MakeMemberField("colorJitter", &Fur::colorJitter, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Color" }));
		fields.push_back(MakeMemberField("multiplyBaseColorTexture", &Fur::multiplyBaseColorTexture, { .category = "Color" }));

		fields.push_back(MakeFieldInfo<Fur, Fur>("lightingStyle", &GetLightingStyle, &SetLightingStyle, { .enumNames = { "Lit", "Toon" }, .category = "Lighting" }));
		fields.push_back(MakeMemberField("wrap", &Fur::wrap, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Lighting", .visibleWhen = litOnly }));
		fields.push_back(MakeMemberField("shadeColor", &Fur::shadeColor, { .isColor = true, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("shadeStrength", &Fur::shadeStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("shadeThreshold", &Fur::shadeThreshold, { .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("shadeSoftness", &Fur::shadeSoftness, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("shadeJitter", &Fur::shadeJitter, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("envAmount", &Fur::envAmount, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("rimStrength", &Fur::rimStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("rimPower", &Fur::rimPower, { .dragSpeed = 0.01f, .minValue = 0.5f, .maxValue = 8.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("backStrength", &Fur::backStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 3.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeMemberField("backPower", &Fur::backPower, { .dragSpeed = 0.05f, .minValue = 0.5f, .maxValue = 16.0f, .category = "Lighting", .visibleWhen = toonOnly }));
		fields.push_back(MakeFieldInfo<Fur, Fur>("shadowCast", &GetShadowCast, &SetShadowCast, { .enumNames = { "Full", "Body" }, .category = "Lighting" }));
		fields.push_back(MakeFieldInfo<Fur, Fur>("selfShadow", &GetSelfShadow, &SetSelfShadow, { .enumNames = { "Full", "Body" }, .category = "Lighting", .visibleWhen = fullCastOnly }));

		fields.push_back(MakeMemberField("stiffness", &Fur::stiffness, { .dragSpeed = 0.5f, .minValue = 1.0f, .maxValue = 300.0f, .category = "Simulation" }));
		fields.push_back(MakeMemberField("damping", &Fur::damping, { .dragSpeed = 0.1f, .minValue = 0.0f, .maxValue = 30.0f, .category = "Simulation" }));
		fields.push_back(MakeMemberField("gravity", &Fur::gravity, { .displayName = "Gravity (cm/s^2)", .dragSpeed = 1.0f, .category = "Simulation" }));
		fields.push_back(MakeMemberField("comb", &Fur::comb, { .dragSpeed = 0.01f, .minValue = -2.0f, .maxValue = 2.0f, .category = "Simulation" }));

		// 고정된 코드의 실수이므로 처음 만들 때 드러나게 한다.
		for (const FieldInfo<Fur>& field : fields)
		{
			if (!field.display.visibleWhen.has_value()) { continue; }

			const auto found = std::ranges::find(fields, field.display.visibleWhen->field, &FieldInfo<Fur>::name);
			const FieldInfo<Fur>* target = found != fields.end() ? &*found : nullptr;
			if (IsValidFieldCondition(field, target)) { continue; }

			Log::Write(LogLevel::Error, "Material", std::format("FurMaterialParameters.{}: visibleWhen must name another int or bool field and list at least one value", field.name));
			assert(false && "FurMaterialParameters field condition is invalid.");
		}
		return fields;
	}

	bool IsInRange(float value, float minValue, float maxValue)
	{
		return std::isfinite(value) && value >= minValue && value <= maxValue;
	}

	bool IsFinitePositive(float value)
	{
		return std::isfinite(value) && value > 0.0f;
	}

	bool IsFiniteNonNegative(float value)
	{
		return std::isfinite(value) && value >= 0.0f;
	}

	bool IsFiniteVector(const Vector3& value)
	{
		return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
	}

	bool IsUnitColor(const Vector3& value)
	{
		return IsInRange(value.x, 0.0f, 1.0f) && IsInRange(value.y, 0.0f, 1.0f) && IsInRange(value.z, 0.0f, 1.0f);
	}
}

const std::vector<FieldInfo<FurMaterialParameters>>& GetFurMaterialFields()
{
	static const std::vector<FieldInfo<FurMaterialParameters>> fields = MakeFurMaterialFields();
	return fields;
}

std::optional<std::string_view> FindInvalidFurMaterialField(const FurMaterialParameters& fur)
{
	if (!IsFinitePositive(fur.length)) { return "length"; }
	if (fur.shellCount < 1 || fur.shellCount > MaxFurShellCount) { return "shellCount"; }
	if (!IsFinitePositive(fur.densityU)) { return "densityU"; }
	if (!IsFinitePositive(fur.densityV)) { return "densityV"; }
	if (!IsFinitePositive(fur.thickness)) { return "thickness"; }
	if (!IsInRange(fur.minLength, 0.0f, 1.0f)) { return "minLength"; }
	if (!IsFinitePositive(fur.bendCurve)) { return "bendCurve"; }
	if (!IsFinitePositive(fur.body)) { return "body"; }
	if (!IsFinitePositive(fur.tipSharp)) { return "tipSharp"; }
	if (!IsInRange(fur.scatter, 0.0f, 1.0f)) { return "scatter"; }
	if (!IsInRange(fur.fineDensity, 1.0f, FLT_MAX)) { return "fineDensity"; }
	if (!IsInRange(fur.fineVariation, 0.0f, 1.0f)) { return "fineVariation"; }
	if (!IsUnitColor(fur.rootColor)) { return "rootColor"; }
	if (!IsUnitColor(fur.tipColor)) { return "tipColor"; }
	if (!IsInRange(fur.rootDarkness, 0.0f, 1.0f)) { return "rootDarkness"; }
	if (!IsInRange(fur.colorJitter, 0.0f, 1.0f)) { return "colorJitter"; }
	if (!IsFiniteNonNegative(fur.wrap)) { return "wrap"; }
	if (!IsUnitColor(fur.shadeColor)) { return "shadeColor"; }
	if (!IsInRange(fur.shadeStrength, 0.0f, 1.0f)) { return "shadeStrength"; }
	if (!IsInRange(fur.shadeThreshold, -1.0f, 1.0f)) { return "shadeThreshold"; }
	if (!IsInRange(fur.shadeSoftness, 0.0f, 1.0f)) { return "shadeSoftness"; }
	if (!IsInRange(fur.shadeJitter, 0.0f, 1.0f)) { return "shadeJitter"; }
	if (!IsFiniteNonNegative(fur.envAmount)) { return "envAmount"; }
	if (!IsFiniteNonNegative(fur.rimStrength)) { return "rimStrength"; }
	if (!IsFinitePositive(fur.rimPower)) { return "rimPower"; }
	if (!IsFiniteNonNegative(fur.backStrength)) { return "backStrength"; }
	if (!IsFinitePositive(fur.backPower)) { return "backPower"; }
	if (!IsFinitePositive(fur.stiffness)) { return "stiffness"; }
	if (!IsFiniteNonNegative(fur.damping)) { return "damping"; }
	if (!IsFiniteVector(fur.gravity)) { return "gravity"; }
	if (!IsFiniteVector(fur.comb)) { return "comb"; }
	return std::nullopt;
}
