#include "CameraCeilingComponent.h"

bool CameraCeilingComponent::Register(TypeRegistry<Component> &registry) {
  using C = CameraCeilingComponent;
  if (!registry.Register<C, Component>(
          "CameraCeilingComponent",
          {.description = "카메라만 막는 천장. 이 오브젝트 아래 메시가 카메라 팔을 막는다(이동·길찾기·소리 영향 없음)"}))
    return false;
  return registry.AddField<C>(
      "blockCamera", [](const C &c) { return c.blockCamera; },
      [](C &c, bool v) {
        c.blockCamera = v;
        return true;
      },
      {.displayName = "카메라 막기"});
}
