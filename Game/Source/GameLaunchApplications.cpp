#include "GameLaunch.h"
#include "Engine.h"
#include "GameApplication.h"
#include "BabyDoll/LevelEditorApplication.h"
#include "BabyDoll/GameStartApplication.h"

namespace GameLaunch
{
int RunGameStart(Engine& engine, const BabyDollOnlineLaunch& launch)
{
	GameStartApplication app(launch);
	try { return engine.Run(app); }
	catch (...) { app.OnShutdown(); throw; }
}
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch)
{
	LevelEditorApplication app(launch);
	return engine.Run(app);
}
int RunThirdPerson(Engine& engine)
{
	GameApplication app;
	return engine.Run(app);
}
}
