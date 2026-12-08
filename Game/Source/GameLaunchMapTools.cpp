#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/PrefabizeLevel.h"
#include "BabyDoll/SpreadBasement.h"

namespace GameLaunch
{
int RunSpreadBasement(Engine& engine, bool resaveOnly)
{
	SpreadBasement::resaveOnly = resaveOnly;
	SpreadBasement app;
	return engine.Run(app);
}
int RunPrefabize(Engine& engine, int mode)
{
	PrefabizeLevel app(mode == 3 ? PrefabizeLevel::Mode::Rest : mode == 2 ? PrefabizeLevel::Mode::Basement : PrefabizeLevel::Mode::FirstFloor);
	return engine.Run(app);
}
}
