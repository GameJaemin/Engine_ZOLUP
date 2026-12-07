#pragma once

#include "Component.h"

/** 소속 객체의 월드 위치와 방향을 AudioSystem의 청취자로 쓴다. World마다 하나만 둔다. */
class AudioListenerComponent final : public Component
{
public:
	AudioListenerComponent();

	/** 소속 객체의 현재 월드 위치와 방향을 청취자로 넘긴다. AudioSystem이나 Transform이 없으면 아무것도 하지 않는다. */
	void Tick(float deltaTime) override;
};
