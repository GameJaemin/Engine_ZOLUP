#pragma once
#include "Component/Component.h"
#include "Reflection/TypeRegistry.h"

/**
 * 카메라만 막는 천장 표시. 천장 아트(메시) 오브젝트에 붙이면 그 아래 모든 정적 메시의
 * 삼각형이 Play에서 카메라 팔을 막는다(CameraCeiling). 이동·길찾기·소리에는 영향이 없다.
 * 맵 아트 천장을 그대로 두고 카메라가 천장 위로 빠지지 않게 할 때 쓴다.
 */
class CameraCeilingComponent final : public Component {
public:
  bool blockCamera = true;
  static bool Register(TypeRegistry<Component> &registry);
};
