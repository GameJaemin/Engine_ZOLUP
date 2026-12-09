#pragma once

#include "Component.h"

/** 소속 객체의 월드 위치와 방향을 그 World의 청취자로 쓴다. 청취자가 없으면 뷰포트가 활성 카메라를 쓴다. 한 World에 하나만 둔다. */
class AudioListenerComponent final : public Component
{
public:
	/** World에 청취자로 등록한다. */
	void BeginPlay() override;

	/** World 등록을 해제한다. */
	void EndPlay() override;
};
