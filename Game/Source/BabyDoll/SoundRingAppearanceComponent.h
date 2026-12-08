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
	// 링 반경은 적이 듣는 실제 반경(발소리·심장 소리 중 큰 값)과 항상 같다(v5 4.5, 8.2). 표시 상한은 두지 않는다.
};

bool RegisterSoundRingAppearanceComponent(ComponentTypeRegistry& registry);
