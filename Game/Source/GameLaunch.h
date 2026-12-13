#pragma once

#include "BabyDoll/BabyDollOnlineLaunch.h"
#include <string>

// 프로젝트 구성이 정한다(Debug, Release는 1, ReleaseGame은 0).
#ifndef SE_WITH_EDITOR
#error SE_WITH_EDITOR must be defined by the project configuration.
#endif

class Engine;
class Component;
template <typename Base> class TypeRegistry;
#if SE_WITH_EDITOR
class EditorExtensionRegistry;
#endif

// Keep command routing independent of application and content implementation headers.
namespace GameLaunch
{
bool RegisterComponents(TypeRegistry<Component>& registry);
#if SE_WITH_EDITOR
// 게임의 에디터 표시와 편집 패널을 등록한다. 에디터가 기본 표시 등록 뒤에 부른다.
bool RegisterEditorExtensions(EditorExtensionRegistry& registry);
#endif
// 시작 창 모드는 Engine 생성자가 정한다. 앱은 실행 중 F11 전환만 맡는다.
#if SE_WITH_EDITOR
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch);
#endif
int RunGameStart(Engine& engine, const BabyDollOnlineLaunch& launch);
int RunThirdPerson(Engine& engine);
}
