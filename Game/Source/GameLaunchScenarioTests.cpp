#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/LevelScenarioTests.h"
#include "BabyDoll/LevelScenarioFlowTests.h"
#include "BabyDoll/LevelScenarioEditTests.h"

namespace GameLaunch
{
int RunScenarioRules()
{
	return LevelScenarioTests::Rules();
}
int RunScenario(Engine& engine)
{
	LevelScenarioTests app;
	return engine.Run(app);
}
int RunScenarioFlow(Engine& engine, bool firstFloor, bool artSwap)
{
	LevelScenarioFlowTests app(firstFloor, artSwap);
	return engine.Run(app);
}
int RunScenarioEdit(Engine& engine)
{
	LevelScenarioEditTests app;
	return engine.Run(app);
}
}
