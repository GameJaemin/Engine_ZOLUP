#pragma once

#include "Component/Component.h"
#include "Core/Math/Vector3.h"

class ComponentTypeRegistry;

// Sound radius 루트에 저장하는 게임 전용 표시 설정. Play 시작 때 재질에 적용한다.
class SoundRingAppearanceComponent final : public Component
{
public:
	Vector3 color{ 0.10f, 0.65f, 0.72f };
	float opacity = 0.3f;
	// 화면에 그리는 링의 최대 반경(cm). 적이 듣는 실제 반경은 바꾸지 않는다.
	float maxRadius = 600.0f;
};

bool RegisterSoundRingAppearanceComponent(ComponentTypeRegistry& registry);
