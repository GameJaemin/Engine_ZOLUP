#include "GameLaunch.h"
#include "Engine.h"
#include "BabyDoll/BabyDollAudioTests.h"
#include "ThirdPerson/ThirdPersonTests.h"
#include "BabyDoll/PrototypeTests.h"
#include "BabyDoll/PrototypeMapTests.h"
#include "BabyDoll/WalkModeTests.h"
#include "BabyDoll/LevelEditorPlayTests.h"
#include "BabyDoll/EditorTitleTests.h"

namespace GameLaunch
{
int RunEditorTitle(Engine& engine)
{
	return RunEditorTitleTests(engine);
}
int RunAudioPreview()
{
	return RunBabyDollAudioPreview();
}
int RunPrototype()
{
	return PrototypeTests::Run();
}
int RunThirdPersonTests()
{
	return ThirdPersonTests::Run();
}
int RunPrototypeMap(Engine& engine)
{
	PrototypeMapTests app;
	return engine.Run(app);
}
int RunPrototypeMap(Engine& engine, const BabyDollOnlineLaunch& launch, bool scenario)
{
	PrototypeMapTests app(launch, scenario);
	return engine.Run(app);
}
int RunWalkModeTests(Engine& engine)
{
	WalkModeTests app;
	return engine.Run(app);
}
int RunEditorPlayTests(Engine& engine)
{
	LevelEditorPlayTests app;
	return engine.Run(app);
}
}
