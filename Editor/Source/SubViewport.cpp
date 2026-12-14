#include "SubViewport.h"

#include <utility>

SubViewport::SubViewport(std::wstring newRenderTargetName)
	: renderTargetName(std::move(newRenderTargetName))
{
	SetRenderTarget(&renderTarget);
}

bool SubViewport::BuildSceneView(SceneView& view)
{
	if (!isPreparedThisFrame) { return false; }
	return BuildVisibleSceneView(view);
}

bool SubViewport::PrepareRenderTarget(std::uint32_t width, std::uint32_t height)
{
	if (renderTarget.GetName().empty())
	{
		isPreparedThisFrame = renderTarget.Initialize(renderTargetName, width, height);
	}
	else
	{
		isPreparedThisFrame = renderTarget.Resize(width, height);
	}
	return isPreparedThisFrame;
}

bool SubViewport::ShutdownRenderTarget()
{
	isPreparedThisFrame = false;
	return renderTarget.Shutdown();
}
