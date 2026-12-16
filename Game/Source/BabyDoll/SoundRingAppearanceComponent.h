#pragma once

#include "Component/Component.h"
#include "Core/Math/Vector3.h"

class Component;
template <typename Base> class TypeRegistry;

// Sound radius 루트에 저장하는 게임 전용 표시 설정. Play 시작 때 재질에 적용한다.
class SoundRingAppearanceComponent final : public Component
{
public:
	// 왼발(파란 발) 걸음의 링 색. 기존 저장 키 color를 그대로 쓴다.
	Vector3 color{ 0.10f, 0.65f, 0.72f };
	// 오른발(빨간 발) 걸음의 링 색. 안쪽으로 갈수록 희미해지는 띠 모양은 셰이더가 그대로 유지한다.
	Vector3 rightColor{ 0.85f, 0.22f, 0.24f };
	float opacity = 0.3f;
	// 화면에 그리는 링의 최대 반경(cm). 적이 듣는 실제 반경(v5 4.5, 8.2)은 바꾸지 않는다.
	// 표시 상한은 4 m로 확정.
	static constexpr float DefaultMaxRadius = 400.0f;
	float maxRadius = DefaultMaxRadius;
	// 유리를 밟거나 오리·라디오가 울릴 때 소리가 퍼지는 범위를 보여 주는 링(노랑). 실제 들리는 반경 그대로 그린다.
	Vector3 objectColor{ 1.0f, 0.82f, 0.12f };
	float objectOpacity = 0.55f;
};

bool RegisterSoundRingAppearanceComponent(TypeRegistry<Component>& registry);
