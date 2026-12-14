#include "WidgetPreviewViewport.h"

#include "Camera/CameraViewInfo.h"

WidgetPreviewViewport::WidgetPreviewViewport()
	: SubViewport(L"Editor.WidgetDesignerPreview")
{
}

bool WidgetPreviewViewport::BuildVisibleSceneView(SceneView& view)
{
	// 미리보기 World에는 객체가 없어 보이는 것은 없다. 렌더러가 받아들이는 시야각과 거리만 맞춘다.
	view.camera.projectionMode = CameraProjectionMode::Perspective;
	view.camera.verticalFovDegrees = 60.0f;
	view.camera.nearClipDistance = 10.0f;
	view.camera.farClipDistance = 1000.0f;
	return true;
}

bool WidgetPreviewViewport::BuildGameInput(const InputState&, InputState&)
{
	return false;
}
