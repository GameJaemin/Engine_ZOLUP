#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/WidgetCaptureTests.h"
#include "BabyDoll/LevelScenarioTests.h"
#include "BabyDoll/LevelScenarioFlowTests.h"
#include "BabyDoll/LevelScenarioEditTests.h"
#include "BabyDoll/HeldItemInteractionTests.h"

namespace GameLaunch
{
int RunHeldItemInteractionTests(Engine& engine)
{
  HeldItemInteractionTests app;
  try { return engine.Run(app); }
  catch (...) { app.OnShutdown(); throw; }
}
int RunWidgetCapture(Engine& engine){WidgetCaptureTests app;return engine.Run(app);}
int RunScenarioRules()
{
	return LevelScenarioTests::Rules();
}
int RunScenario(Engine& engine, bool floorsOnly)
{
	LevelScenarioTests app;
	app.floorsOnly = floorsOnly;
	try { return engine.Run(app); }
	catch (...) { app.OnShutdown(); throw; }
}
int RunScenarioFlow(Engine& engine, bool firstFloor, bool artSwap)
{
	LevelScenarioFlowTests app(firstFloor, artSwap);
	try { return engine.Run(app); }
	catch (...) { app.OnShutdown(); throw; }
}
int RunScenarioEdit(Engine& engine)
{
	LevelScenarioEditTests app;
	return engine.Run(app);
}
}
