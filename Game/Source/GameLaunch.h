#pragma once

#include "BabyDoll/BabyDollOnlineLaunch.h"
#include <array>
#include <string>
#include <vector>

class Engine;
class Component;
template <typename Base> class TypeRegistry;

// Keep command routing independent of application and content implementation headers.
namespace GameLaunch
{
struct ContentKitOptions
{
	bool variantsOnly = false;
	bool viewPower = false;
	bool hideCamera = false;
	std::string playMap;
	std::vector<std::array<float, 4>> views;
	int crawlCapture = -1;
	bool crawlReverse = false;
};
bool RegisterComponents(TypeRegistry<Component>& registry);
int RunPrototype();
int RunThirdPersonTests();
int RunScenarioRules();
int RunWidgetCapture(Engine& engine);
int RunBodyHeartVisualTests(Engine& engine);
int RunStitchCreatureAnimationTests(Engine& engine);
int RunHeldItemInteractionTests(Engine& engine);
int RunAudioPreview();
int RunContentKit(Engine& engine, bool exportKit, bool overview, const ContentKitOptions& options);
int RunSpreadBasement(Engine& engine, bool resaveOnly);
int RunRenderMap1F(Engine& engine, const std::string& dumpLevel);
int RunPrefabize(Engine& engine, int mode);
int RunPlaySpawnAudit(Engine& engine, int mode);
int RunContentAuthoring(Engine& engine);
int RunHidingAuthoring(Engine& engine);
int RunTriggerAuthoring(Engine& engine);
int RunWindowTests(Engine& engine);
int RunScenarioGuide(Engine& engine);
int RunPlayerCapture(Engine& engine);
int RunScenarioReview(Engine& engine, bool basement);
int RunHideSmashReview(Engine& engine, bool tableViews);
int RunStitchStuckTest(Engine& engine);
int RunScenarioEdit(Engine& engine);
int RunScenarioFlow(Engine& engine, bool firstFloor, bool artSwap);
int RunPrototypeMap(Engine& engine);
int RunPrototypeMap(Engine& engine, const BabyDollOnlineLaunch& launch, bool scenario = false);
int RunScenario(Engine& engine, bool floorsOnly = false);
int RunWalkModeTests(Engine& engine);
int RunEditorPlayTests(Engine& engine);
int RunEditorTitle(Engine& engine);
int RunWalk(Engine& engine, const std::string& path, bool test, bool capture);
int RunReview(Engine& engine, const std::string& path);
// 시작 창 모드는 Engine 생성자가 정한다. 앱은 실행 중 F11 전환만 맡는다.
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch);
int RunGameStart(Engine& engine, const BabyDollOnlineLaunch& launch, bool test = false);
int RunThirdPerson(Engine& engine);
}
