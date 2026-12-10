#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/PrefabizeLevel.h"
#include "BabyDoll/SpreadBasement.h"
#include "BabyDoll/RenderMap1F.h"

namespace GameLaunch
{
int RunSpreadBasement(Engine& engine, bool resaveOnly)
{
	SpreadBasement::resaveOnly = resaveOnly;
	SpreadBasement app;
	return engine.Run(app);
}
int RunRenderMap1F(Engine& engine, const std::string& dumpLevel)
{
	RenderMap1F app(RenderMap1F::Mode::Dump, dumpLevel);
	return engine.Run(app);
}
int RunPrefabize(Engine& engine, int mode)
{
	PrefabizeLevel app(mode == 3 ? PrefabizeLevel::Mode::Rest : mode == 2 ? PrefabizeLevel::Mode::Basement : PrefabizeLevel::Mode::FirstFloor);
	return engine.Run(app);
}
}
