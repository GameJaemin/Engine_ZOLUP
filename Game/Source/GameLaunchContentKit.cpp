#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/ContentKitTests.h"

namespace GameLaunch
{
int RunContentKit(Engine& engine, bool exportKit, bool overview, const ContentKitOptions& options)
{
	ContentKitTests::variantsOnly = options.variantsOnly;
	ContentKitTests::viewPower = options.viewPower;
	ContentKitTests::hideCamera = options.hideCamera;
	ContentKitTests::playMap = options.playMap;
	ContentKitTests::views = options.views;
	ContentKitTests::crawlCapture = options.crawlCapture;
	ContentKitTests::crawlReverse = options.crawlReverse;
	ContentKitTests app(exportKit, overview);
	return engine.Run(app);
}
}
