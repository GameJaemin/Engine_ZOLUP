#include "D3D12Renderer.h"


namespace Hakko
{

#pragma region FrameControl

void D3D12Renderer::WaitGPUProcess()
{
	if (fence->GetCompletedValue() < frameFenceValues[cpuFrameIndex])
	{
		fence->SetEventOnCompletion(frameFenceValues[cpuFrameIndex], fenceEvent);
		WaitForSingleObject(fenceEvent, INFINITE);
	}
}

void D3D12Renderer::SignalFence()
{
	renderCMDQueue->Signal(fence.Get(), currentFenceValue);
	frameFenceValues[cpuFrameIndex] = currentFenceValue;

	currentFenceValue++;
}

#pragma endregion



#if RENDER_PROFILE_MODE == RENDER_PROFILE_ENABLE
#pragma region Profile

void D3D12Renderer::ProfileStart()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	profileStamp = now.QuadPart;
}

void D3D12Renderer::ProfileLap(DX12_ProfileSection section)
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	profileAccum[section] += now.QuadPart - profileStamp;
	profileStamp = now.QuadPart;
}

void D3D12Renderer::ProfileFrameEnd()
{
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);

	if (profileWindowStamp == 0)
	{
		profileWindowStamp = now.QuadPart;
		profileFrameCount = 0;
		profileDrawCount = 0;
		for (size_t s = 0; s < ProfileSection_Count; s++)
			profileAccum[s] = 0;
		return;
	}

	profileFrameCount++;
	if (profileFrameCount < PROFILE_WINDOW_FRAMES)
		return;

	LARGE_INTEGER freq;
	QueryPerformanceFrequency(&freq);
	const double toMs = 1000.0 / (double)freq.QuadPart / (double)profileFrameCount;

	for (size_t s = 0; s < ProfileSection_Count; s++)
	{
		profileResult[s] = (float)((double)profileAccum[s] * toMs);
		profileAccum[s] = 0;
	}
	profileFrameMs = (float)((double)(now.QuadPart - profileWindowStamp) * toMs);

	wchar_t line[512];
	swprintf_s(line, 512,
		L"[Profile] frame %.3f ms | draws %u | read %.3f sort %.3f cond %.3f data %.3f wait %.3f upload %.3f etc %.3f | record %.3f exec %.3f present %.3f release %.3f\n",
		profileFrameMs, (UINT)(profileDrawCount / profileFrameCount),
		profileResult[ProfileSection_ReadTransferBox], profileResult[ProfileSection_SortRenderId], profileResult[ProfileSection_GetConditionData],
		profileResult[ProfileSection_GetData], profileResult[ProfileSection_WaitGPU], profileResult[ProfileSection_UploadData], profileResult[ProfileSection_SketchEtc],
		profileResult[ProfileSection_Record], profileResult[ProfileSection_Execute], profileResult[ProfileSection_Present], profileResult[ProfileSection_Release]);
	OutputDebugStringW(line);

	profileWindowStamp = now.QuadPart;
	profileFrameCount = 0;
	profileDrawCount = 0;
}

#pragma endregion
#endif



#pragma region LayerControl

bool D3D12Renderer::InitCanvasLayer()
{
	for (size_t i = 0; i < FRAME_COUNT; i++)
	{
		renderFrames[i].layerList.assign(RENDER_LAYER_MAX, {});
	}

	layerCount = 1;


	return true;
}

void D3D12Renderer::UpdateCanvasLayer()
{
	size_t count = DataHub::LayerList.size();

	if (count > RENDER_LAYER_MAX)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[Layer] 레이어 수가 RENDER_LAYER_MAX 를 넘음 (넘치는 레이어는 안 그림)");
		count = RENDER_LAYER_MAX;
	}

	layerCount = (UINT8)count;
}

#pragma endregion

}
