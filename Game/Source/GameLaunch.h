#pragma once

#include "BabyDoll/BabyDollOnlineLaunch.h"
#include <string>

class Engine;
class Component;
template <typename Base> class TypeRegistry;

// Keep command routing independent of application and content implementation headers.
namespace GameLaunch
{
bool RegisterComponents(TypeRegistry<Component>& registry);
// 시작 창 모드는 Engine 생성자가 정한다. 앱은 실행 중 F11 전환만 맡는다.
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch);
int RunGameStart(Engine& engine, const BabyDollOnlineLaunch& launch);
int RunThirdPerson(Engine& engine);
}
