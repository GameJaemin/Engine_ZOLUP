#include "SoundRingAppearanceComponent.h"

#include "Reflection/TypeRegistry.h"

#include <cmath>

bool RegisterSoundRingAppearanceComponent(TypeRegistry<Component>& registry)
{
	using C = SoundRingAppearanceComponent;
	const auto unit = [](float value) { return std::isfinite(value) && value >= 0.0f && value <= 1.0f; };
	return registry.Register<C, Component>("SoundRingAppearanceComponent",
		{ .description = "Sound radius 루트의 소리 링 색상(왼발/오른발)·불투명도·최대 표시 반경, 사물 소리(유리·오리·라디오) 링 색상. 맵에 저장되며 Play 시작 때 적용된다. 띠 폭은 12cm다." })
		&& registry.AddField<C>("color", [](const C& c) { return c.color; },
			[unit](C& c, const Vector3& value)
			{
				if (!unit(value.x) || !unit(value.y) || !unit(value.z)) { return false; }
				c.color = value;
				return true;
			}, { .displayName = "왼발(파란 발) 링 색상 (Play 시 적용)", .minValue = 0, .maxValue = 1, .isColor = true })
		&& registry.AddField<C>("rightColor", [](const C& c) { return c.rightColor; },
			[unit](C& c, const Vector3& value)
			{
				if (!unit(value.x) || !unit(value.y) || !unit(value.z)) { return false; }
				c.rightColor = value;
				return true;
			}, { .displayName = "오른발(빨간 발) 링 색상 (Play 시 적용)", .minValue = 0, .maxValue = 1, .isColor = true })
		&& registry.AddField<C>("opacity", [](const C& c) { return c.opacity; },
			[unit](C& c, float value)
			{
				if (!unit(value)) { return false; }
				c.opacity = value;
				return true;
			}, { .displayName = "링 불투명도 (Play 시 적용)", .dragSpeed = 0.01f, .minValue = 0, .maxValue = 1 })
		&& registry.AddField<C>("maxRadius", [](const C& c) { return c.maxRadius; },
			[](C& c, float value)
			{
				if (!std::isfinite(value) || value < 10.0f || value > 10000.0f) { return false; }
				c.maxRadius = value;
				return true;
			}, { .displayName = "링 최대 표시 반경 cm (적이 듣는 반경은 그대로)", .dragSpeed = 5.0f, .minValue = 10, .maxValue = 10000 })
		&& registry.AddField<C>("objectColor", [](const C& c) { return c.objectColor; },
			[unit](C& c, const Vector3& value)
			{
				if (!unit(value.x) || !unit(value.y) || !unit(value.z)) { return false; }
				c.objectColor = value;
				return true;
			}, { .displayName = "사물 소리 링 색상 (유리·오리·라디오, Play 시 적용)", .minValue = 0, .maxValue = 1, .isColor = true })
		&& registry.AddField<C>("objectOpacity", [](const C& c) { return c.objectOpacity; },
			[unit](C& c, float value)
			{
				if (!unit(value)) { return false; }
				c.objectOpacity = value;
				return true;
			}, { .displayName = "사물 소리 링 불투명도 (Play 시 적용)", .dragSpeed = 0.01f, .minValue = 0, .maxValue = 1 });
}
