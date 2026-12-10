#pragma once

#include "Component/Component.h"
#include "Core/Math/Vector3.h"

class Component;
template <typename Base> class TypeRegistry;

// Sound radius 루트에 저장하는 게임 전용 표시 설정. Play 시작 때 재질에 적용한다.
class SoundRingAppearanceComponent final : public Component
{
public:
	Vector3 color{ 0.10f, 0.65f, 0.72f };
	float opacity = 0.3f;
	// 화면에 그리는 링의 최대 반경(cm). 적이 듣는 실제 반경(v5 4.5, 8.2)은 바꾸지 않는다.
	// 표시 상한은 4 m로 확정.
	static constexpr float DefaultMaxRadius = 400.0f;
	float maxRadius = DefaultMaxRadius;
};

bool RegisterSoundRingAppearanceComponent(TypeRegistry<Component>& registry);
