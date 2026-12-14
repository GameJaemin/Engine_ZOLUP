#include "GameLaunch.h"
#include "Engine.h"
#if SE_WITH_EDITOR
#include "EditorApplication.h"
#endif
#include "GameApplication.h"
#include "BabyDoll/GameStartApplication.h"
#include "BabyDoll/PrototypeMapComponent.h"

namespace
{
// Online options the map runner reads when its Play starts (PrototypeMap::onlineLaunch).
// Set for one run and cleared on every exit, exceptions included.
struct OnlineLaunchScope
{
	explicit OnlineLaunchScope(const BabyDollOnlineLaunch& launch)
	{
		if (launch.host || launch.join) { PrototypeMap::onlineLaunch = launch; }
	}
	~OnlineLaunchScope() { PrototypeMap::onlineLaunch.reset(); }

	OnlineLaunchScope(const OnlineLaunchScope&) = delete;
	OnlineLaunchScope& operator=(const OnlineLaunchScope&) = delete;
};
}

namespace GameLaunch
{
int RunGameStart(Engine& engine, const BabyDollOnlineLaunch& launch)
{
	OnlineLaunchScope online(launch);
	GameStartApplication app;
	try { return engine.Run(app); }
	catch (...) { app.OnShutdown(); throw; }
}
#if SE_WITH_EDITOR
int RunEditor(Engine& engine, const BabyDollOnlineLaunch& launch)
{
	OnlineLaunchScope online(launch);
	EditorApplication editor(&RegisterEditorExtensions);
	return engine.Run(editor);
}
#endif
int RunThirdPerson(Engine& engine)
{
	GameApplication app;
	return engine.Run(app);
}
}
