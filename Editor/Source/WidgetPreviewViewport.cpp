#include "WidgetPreviewViewport.h"

#include "Camera/CameraViewInfo.h"

WidgetPreviewViewport::WidgetPreviewViewport()
{
	SetRenderTarget(&renderTarget);
}

bool WidgetPreviewViewport::BuildSceneView(SceneView& view)
{
	if (!shouldRender) { return false; }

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

bool WidgetPreviewViewport::PrepareRenderTarget(std::uint32_t width, std::uint32_t height)
{
	if (renderTarget.GetName().empty())
	{
		shouldRender = renderTarget.Initialize(L"Editor.WidgetDesignerPreview", width, height);
	}
	else
	{
		shouldRender = renderTarget.Resize(width, height);
	}
	return shouldRender;
}

bool WidgetPreviewViewport::ShutdownRenderTarget()
{
	shouldRender = false;
	return renderTarget.Shutdown();
}
