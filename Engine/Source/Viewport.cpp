#include "Viewport.h"

#include "Component/AudioListenerComponent.h"
#include "Component/CameraComponent.h"
#include "Component/TransformComponent.h"
#include "Core/Math/Transform.h"
#include "GameObject.h"
#include "Input/InputState.h"
#include "World.h"
#include "WorldContext.h"

AudioListenerPose MakeAudioListenerPose(const Vector3& position, const Quaternion& rotation)
{
	const Matrix4x4 matrix = Matrix4x4::CreateFromQuaternion(rotation);
	// 행 벡터 기준이라 세 번째 행이 로컬 +Z(정면), 두 번째 행이 로컬 +Y(위)를 회전한 결과다.
	return { position, { matrix.m[2][0], matrix.m[2][1], matrix.m[2][2] }, { matrix.m[1][0], matrix.m[1][1], matrix.m[1][2] } };
}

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
	view.colorGrading = camera->GetColorGrading();
	view.sharpness = camera->GetSharpness();
	view.usesDisplayGamma = true;
	view.postProcessPasses = camera->MakePostProcessPasses();
	return true;
}

bool Viewport::BuildGameInput(const InputState& windowInput, InputState& gameInput)
{
	gameInput = windowInput;
	return true;
}

bool Viewport::BuildCursorMode(CursorMode& mode)
{
	// 멈춘 칸은 편집 중이거나 일시정지한 World라 게임 코드의 요청을 따르지 않는다.
	if (context == nullptr || !context->IsRunning()) { return false; }

	const World* world = context->GetWorld();
	if (world == nullptr) { return false; }

	mode = world->GetCursorMode();
	return true;
}

bool Viewport::BuildAudioListener(AudioListenerPose& pose)
{
	if (context == nullptr) { return false; }

	const World* world = context->GetWorld();
	if (world == nullptr) { return false; }

	// 청취자 컴포넌트가 있으면 소속 객체의 월드 Transform으로 듣는다.
	if (const AudioListenerComponent* listener = world->FindAudioListener())
	{
		if (const TransformComponent* transform = listener->GetGameObject()->GetComponent<TransformComponent>())
		{
			const Transform worldTransform = transform->GetWorldTransform();
			pose = MakeAudioListenerPose(worldTransform.position, worldTransform.rotation);
			return true;
		}
	}

	// 없으면 화면을 그리는 활성 카메라로 듣는다. 꺼진 객체의 카메라는 BuildSceneView처럼 없는 것으로 본다.
	const CameraComponent* camera = world->GetActiveCamera();
	CameraViewInfo view;
	if (camera == nullptr || !camera->IsOwnerActive() || !camera->GetCameraViewInfo(view)) { return false; }

	pose = MakeAudioListenerPose(view.position, view.rotation);
	return true;
}
