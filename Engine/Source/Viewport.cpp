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
	// 꺼진 객체의 카메라는 없는 것으로 본다. 지정은 그대로라 다시 켜면 이 카메라로 돌아온다.
	if (camera == nullptr || !camera->IsOwnerActive() || !camera->GetCameraViewInfo(view.camera)) { return false; }

	view.saturation = camera->GetSaturation();
	view.postProcessPasses = camera->MakePostProcessPasses();
	return true;
}

bool Viewport::BuildGameInput(const InputState& windowInput, InputState& gameInput)
{
	gameInput = windowInput;
	return true;
}
