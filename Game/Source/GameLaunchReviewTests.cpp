#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/LevelScenarioReviewTests.h"
#include "BabyDoll/HideSmashReviewTests.h"
#include "BabyDoll/StitchStuckTests.h"
#include "BabyDoll/LevelScenarioGuideTests.h"
#include "BabyDoll/PlayerCharacterCaptureTests.h"
#include "BabyDoll/GamePlayWindowTests.h"

namespace GameLaunch
{
int RunScenarioReview(Engine& engine, bool basement)
{
	LevelScenarioReviewTests app(basement);
	return engine.Run(app);
}
int RunHideSmashReview(Engine& engine, bool tableViews)
{
	HideSmashReviewTests app(tableViews);
	return engine.Run(app);
}
int RunStitchStuckTest(Engine& engine)
{
	StitchStuckTests app;
	return engine.Run(app);
}
int RunScenarioGuide(Engine& engine)
{
	LevelScenarioGuideTests app;
	try { return engine.Run(app); }
	catch (...) { app.OnShutdown(); throw; }
}
int RunPlayerCapture(Engine& engine)
{
	PlayerCharacterCaptureTests app;
	return engine.Run(app);
}
int RunWindowTests(Engine& engine)
{
	GamePlayWindowTests app;
	return engine.Run(app);
}
}
