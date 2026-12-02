#include "Viewport.h"

#include "Component/CameraComponent.h"
#include "Input/InputState.h"
#include "World.h"
#include "WorldContext.h"

Viewport::Viewport() = default;
Viewport::~Viewport() = default;

bool Viewport::BuildSceneView(SceneView& view)
{
	if (context == nullptr) { return false; }

	World* world = context->GetWorld();
	if (world == nullptr) { return false; }

	const CameraComponent* camera = world->GetActiveCamera();
	if (camera == nullptr || !camera->GetCameraViewInfo(view.camera)) { return false; }

	view.saturation = camera->GetSaturation();
	view.postProcessPasses = camera->MakePostProcessPasses();
	return true;
}

bool Viewport::BuildGameInput(const InputState& windowInput, InputState& gameInput)
{
	gameInput = windowInput;
	return true;
}
