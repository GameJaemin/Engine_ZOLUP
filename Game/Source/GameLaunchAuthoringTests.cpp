#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/ContentAuthoringTests.h"
#include "BabyDoll/HidingAuthoringTests.h"
#include "BabyDoll/TriggerAuthoringTests.h"
#include "BabyDoll/PlaySpawnAuditTests.h"

namespace GameLaunch
{
int RunContentAuthoring(Engine& engine)
{
	ContentAuthoringTests app;
	return engine.Run(app);
}
int RunHidingAuthoring(Engine& engine)
{
	HidingAuthoringTests app;
	return engine.Run(app);
}
int RunTriggerAuthoring(Engine& engine)
{
	TriggerAuthoringTests app;
	return engine.Run(app);
}
int RunPlaySpawnAudit(Engine& engine, int mode)
{
	PlaySpawnAuditTests app(mode);
	return engine.Run(app);
}
}
