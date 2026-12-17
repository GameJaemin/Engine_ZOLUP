#include "Renderer/ToonShadeFields.h"

#include <cmath>
#include <utility>

namespace
{
	/** 멤버를 그대로 읽고 쓰는 속성을 만든다. 범위 검사는 편집한 뒤 FindInvalidToonShadeField가 한 번에 한다. */
	template <typename Value>
	FieldInfo<ToonShadeParameters> MakeMemberField(std::string_view name, Value ToonShadeParameters::* member, FieldDisplay display)
	{
		const auto setter = [member](ToonShadeParameters& toon, const Value& value) { toon.*member = value; };
		return MakeFieldInfo<ToonShadeParameters, ToonShadeParameters>(name, member, setter, std::move(display));
	}

	std::vector<FieldInfo<ToonShadeParameters>> MakeToonShadeFields()
	{
		using Toon = ToonShadeParameters;

		// 드래그 범위는 FurViewer 편집 화면을 따랐다.
		std::vector<FieldInfo<Toon>> fields;
		fields.push_back(MakeMemberField("shadeColor", &Toon::shadeColor, { .isColor = true, .category = "Toon" }));
		fields.push_back(MakeMemberField("shadeStrength", &Toon::shadeStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("shadeThreshold", &Toon::shadeThreshold, { .dragSpeed = 0.01f, .minValue = -1.0f, .maxValue = 1.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("shadeSoftness", &Toon::shadeSoftness, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 1.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("envAmount", &Toon::envAmount, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("rimStrength", &Toon::rimStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("rimPower", &Toon::rimPower, { .dragSpeed = 0.01f, .minValue = 0.5f, .maxValue = 8.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("specStrength", &Toon::specStrength, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Toon" }));
		fields.push_back(MakeMemberField("ambient", &Toon::ambient, { .dragSpeed = 0.01f, .minValue = 0.0f, .maxValue = 2.0f, .category = "Toon" }));
		return fields;
	}

	bool IsInRange(float value, float minValue, float maxValue)
	{
		return std::isfinite(value) && value >= minValue && value <= maxValue;
	}

	bool IsUnitColor(const Vector3& value)
	{
		return IsInRange(value.x, 0.0f, 1.0f) && IsInRange(value.y, 0.0f, 1.0f) && IsInRange(value.z, 0.0f, 1.0f);
	}

	bool IsFiniteNonNegative(float value)
	{
		return std::isfinite(value) && value >= 0.0f;
	}
}

const std::vector<FieldInfo<ToonShadeParameters>>& GetToonShadeFields()
{
	static const std::vector<FieldInfo<ToonShadeParameters>> fields = MakeToonShadeFields();
	return fields;
}

std::optional<std::string_view> FindInvalidToonShadeField(const ToonShadeParameters& toon)
{
	if (!IsUnitColor(toon.shadeColor)) { return "shadeColor"; }
	if (!IsInRange(toon.shadeStrength, 0.0f, 1.0f)) { return "shadeStrength"; }
	if (!IsInRange(toon.shadeThreshold, -1.0f, 1.0f)) { return "shadeThreshold"; }
	if (!IsInRange(toon.shadeSoftness, 0.0f, 1.0f)) { return "shadeSoftness"; }
	if (!IsFiniteNonNegative(toon.envAmount)) { return "envAmount"; }
	if (!IsFiniteNonNegative(toon.rimStrength)) { return "rimStrength"; }
	if (!(std::isfinite(toon.rimPower) && toon.rimPower > 0.0f)) { return "rimPower"; }
	if (!IsFiniteNonNegative(toon.specStrength)) { return "specStrength"; }
	if (!IsFiniteNonNegative(toon.ambient)) { return "ambient"; }
	return std::nullopt;
}
