#include "GameLaunch.h"
#include "Engine.h"
#include "GameApplication.h"
#include "BabyDoll/LevelWalkApplication.h"
#include "BabyDoll/LevelReviewApplication.h"
#include "BabyDoll/LevelEditorApplication.h"

namespace GameLaunch
{
int RunWalk(Engine& engine, const std::string& path, bool test, bool capture)
{
	LevelWalkApplication app(path, test, capture);
	return engine.Run(app);
}
int RunReview(Engine& engine, const std::string& path)
{
	LevelReviewApplication app(path);
	return engine.Run(app);
}
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch, bool fullscreen)
{
	LevelEditorApplication app(launch, fullscreen);
	return engine.Run(app);
}
int RunThirdPerson(Engine& engine)
{
	GameApplication app;
	return engine.Run(app);
}
}
