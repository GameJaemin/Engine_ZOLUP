#include "D3D12Renderer.h"

#include "D3D12Core.h"
#include "ThreadAllocator.h"

#include <bit>


namespace Hakko
{

using namespace std;


#pragma region Helper

static UINT PickLimit(UINT value, UINT fallback, UINT max)
{
	if (value == 0)
		return fallback;
	if (value > max)
		return max;
	return value;
}

static std::wstring GetExecutableDirectory()
{
	std::wstring path(MAX_PATH, L'\0');
	DWORD len = 0;
	for (;;)
	{
		len = GetModuleFileNameW(nullptr, path.data(), (DWORD)path.size());
		if (len == 0)
			return L"";
		if (len < path.size())
			break;
		path.resize(path.size() * 2);
	}
	path.resize(len);

	const size_t slash = path.find_last_of(L"\\/");
	return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
}


static D3D_PRIMITIVE_TOPOLOGY ToTopology(DataHub::DrawProp_Topology topology)
{
	switch (topology)
	{
	default:
	case DataHub::DrawProp_Topology_TriangleList:	return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
	case DataHub::DrawProp_Topology_TriangleStrip:	return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
	case DataHub::DrawProp_Topology_LineList:		return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
	case DataHub::DrawProp_Topology_LineStrip:		return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
	case DataHub::DrawProp_Topology_PointList:		return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
	}
}


static DataHub::RenderIdProvider* GetRenderIdProvider(DataHub::RenderIDType type)
{
	using namespace DataHub;

	static RenderIdNone none;
	static RenderIdOpaque opq;
	static RenderIdTranslucent tp;
	static RenderIdShadow sdw;
	static RenderIdScreen sc;

	switch (type)
	{
	default:
	case RenderIdType_None:			return &none;
	case RenderIdType_Opaque:		return &opq;
	case RenderIdType_Translucent:	return &tp;
	case RenderIdType_Shadow:		return &sdw;
	case RenderIdType_Screen:		return &sc;
	}
}

static void RadixSortRenderKeys(std::vector<DX12_RenderRequestProxy>& data, std::vector<DX12_RenderRequestProxy>& scratch, bool ascending)
{

	const size_t n = data.size();
	if (n < 2)
		return;

	if (n <= 32)
	{
		for (size_t i = 1; i < n; i++)
		{
			const DX12_RenderRequestProxy item = data[i];
			size_t j = i;

			if (ascending)
			{
				while (j > 0 && data[j - 1].renderId > item.renderId) { data[j] = data[j - 1]; j--; }
			}
			else
			{
				while (j > 0 && data[j - 1].renderId < item.renderId) { data[j] = data[j - 1]; j--; }
			}

			data[j] = item;
		}
		return;
	}

	scratch.resize(n);
	DX12_RenderRequestProxy* src = data.data();
	DX12_RenderRequestProxy* dst = scratch.data();
	const uint8_t flip = ascending ? 0 : 0xFF;

	uint32_t countLists[8][256] = {};

	for (size_t i = 0; i < n; i++)
	{
		const RenderID key = src[i].renderId;

		for (int p = 0; p < 8; p++)
			countLists[p][(uint8_t)((key >> (p * 8)) & 0xFF) ^ flip]++;
	}

	for (int p = 0; p < 8; p++)
	{
		const int shift = p * 8;
		uint32_t* counts = countLists[p];

		if (counts[(uint8_t)((src[0].renderId >> shift) & 0xFF) ^ flip] == n)
			continue;

		uint32_t offset = 0;
		for (int b = 0; b < 256; b++)
		{
			const uint32_t c = counts[b];
			counts[b] = offset;
			offset += c;
		}

		for (size_t i = 0; i < n; i++)
			dst[counts[(uint8_t)((src[i].renderId >> shift) & 0xFF) ^ flip]++] = src[i];

		std::swap(src, dst);
	}

	if (src != data.data())
		memcpy(data.data(), src, n * sizeof(DX12_RenderRequestProxy));
}

static void ClearPassData(DX12_RenderFrame& renderFrame, size_t layerCount)
{
	for (size_t p = 0; p < layerCount; p++)
	{
		auto& layer = renderFrame.layerList[p];

		layer.conditionRenderData = {};
		layer.lightRenderData = {};
		layer.shadowPresetRenderData = {};
		layer.layerRenderData = {};
	}
}

#pragma endregion



#pragma region Constructor

D3D12Renderer::D3D12Renderer(const RenderLimits& limits) :
	requestedLimits(limits),
	RES_COLLECT_FREQ(RenderTuning().resCollectFreq),
	STEX_COLLECT_THRESHOLD((UINT16)RenderTuning().texCollectThreshold),	

	CB_AREA_INIT_SIZE_DEFAULT(PickLimit(limits.cbAreaInitNum, RenderLimits().cbAreaInitNum, UINT_MAX)),
	CB_AREA_SHRINK_FREQ(limits.cbAreaShrinkFreq),
	CB_AREA_SHRINK_THRESHOLD(PickLimit(limits.cbAreaShrinkThreshold, RenderLimits().cbAreaShrinkThreshold, UINT_MAX)),

	RTV_HEAP_NUM_DESCS(PickLimit(limits.rtvDescriptors, RenderLimits().rtvDescriptors, UINT_MAX)),
	DSV_HEAP_NUM_DESCS(PickLimit(limits.dsvDescriptors, RenderLimits().dsvDescriptors, UINT_MAX)),
	RV_HEAP_NUM_DESCS(PickLimit(limits.rvDescriptors, RenderLimits().rvDescriptors, D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_1)),
	
	backBufferIndex(0),
	cpuFrameIndex(0),
	currentFrameCount(0),
	layerCount(0),

	vsync(true),
	tearingSupported(false),
	suspended(false),

	DEFAULT_HEAP_PROPS(D3D12_HEAP_TYPE_DEFAULT),
	UPLOAD_HEAP_PROPS(D3D12_HEAP_TYPE_UPLOAD)
{
}

#pragma endregion



#pragma region Lifecycle

bool D3D12Renderer::Init(HWND hwnd, int width, int height)
{
	hWnd = hwnd;
	defaultShaderDir = GetExecutableDirectory() + L"Render/D3D12/shader";

	if (requestedLimits.rvDescriptors > D3D12_MAX_SHADER_VISIBLE_DESCRIPTOR_HEAP_SIZE_TIER_1)
		DebugReport(DataHub::RenderReport_Init, L"[Init] limits.rvDescriptors 가 셰이더 가시 힙 상한 (1,000,000) 을 넘어 상한으로 클램프");

	if (FRAME_COUNT > 3 || FRAME_COUNT < 2)
		return false;
	


	#pragma region Debug
	#ifdef _DEBUG
	ComPtr<ID3D12Debug> debugController;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) 
		debugController->EnableDebugLayer();

	#endif

	HRESULT hr = {};
	#pragma endregion



	#pragma region Core

	IDXGIFactory4* factory = D3D12Core::getInstance().GetFactory();
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	#pragma endregion



	#pragma region CmdQueue

	renderCMDQueue = D3D12Core::getInstance().GetDirectQueue();


	bool cmdOk = true;

	for (size_t i = 0; i < FRAME_COUNT; i++)
		cmdOk = cmdOk && SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&renderCMDAllocators_Master[i])));
	cmdOk = cmdOk && SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&uploadCMDAllocator)));

	cmdOk = cmdOk && SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, renderCMDAllocators_Master[0].Get(), nullptr, IID_PPV_ARGS(&renderCMDList_Master)));

	if (!cmdOk)
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 커맨드 할당자 / 리스트 생성 실패");
		return false;
	}

	hr = renderCMDList_Master->Close();

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
	cmdAllocators = make_unique<CMDAllocators>();
	if (!cmdAllocators->Init(ThreadAllocator::getInstance().GetWorkerCount() - 1))
		return false;
#endif


	copyCMDQueue = D3D12Core::getInstance().GetCopyQueue();

	bool copyOk = copyCMDQueue != nullptr;

	copyOk = copyOk && SUCCEEDED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COPY, IID_PPV_ARGS(&copyCMDAllocator)));
	copyOk = copyOk && SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_COPY, copyCMDAllocator.Get(), nullptr, IID_PPV_ARGS(&copyCMDList)));

	if (!copyOk)
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 카피 큐 / 할당자 / 리스트 생성 실패");
		return false;
	}

	copyCMDList->Close();

	#pragma endregion



	#pragma region SwapChain

	bbWidth = (UINT)width;
	bbHeight = (UINT)height;

	DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
	swapChainDesc.BufferCount = FRAME_COUNT;
	swapChainDesc.Width = bbWidth;
	swapChainDesc.Height = bbHeight;
	swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
	swapChainDesc.SampleDesc.Count = 1;

	ComPtr<IDXGIFactory5> factory5;
	BOOL allowTearing = FALSE;
	if (SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory5))) &&
		SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allowTearing, sizeof(allowTearing))))
		tearingSupported = allowTearing == TRUE;
	swapChainDesc.Flags = tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;

	ComPtr<IDXGISwapChain1> sc;
	hr = factory->CreateSwapChainForHwnd(
		renderCMDQueue,
		hWnd,
		&swapChainDesc,
		nullptr,
		nullptr,
		&sc
	);

	if (SUCCEEDED(hr))
		hr = sc.As(&swapChain);

	if (FAILED(hr))
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 스왑체인 생성 실패");
		return false;
	}

	factory->MakeWindowAssociation(hWnd, DXGI_MWA_NO_ALT_ENTER);

	#pragma endregion



	#pragma region RT

	rtvHeap = make_unique<RTVHeap>(RTV_HEAP_NUM_DESCS, FRAME_COUNT);

	if (!rtvHeap->IsValid())
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] RTV 힙 생성 실패");
		return false;
	}


	D3D12_RENDER_TARGET_VIEW_DESC nullDesc = {};
	nullDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	nullDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	UINT nullIndex;
	rtvHeap->SetRTV(nullptr, &nullDesc, nullIndex);
	nullRTVHandle = rtvHeap->GetCPUHandle(nullIndex);
	

	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
	rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	for (UINT n = 0; n < FRAME_COUNT; n++)
	{
		hr = swapChain->GetBuffer(n, IID_PPV_ARGS(&backBuffers[n]));

		if (FAILED(hr))
		{
			DebugReport(DataHub::RenderReport_Init, L"[Init] 백버퍼 가져오기 실패");
			return false;
		}

		UINT rtvIndex;
		rtvHeap->SetRTV(backBuffers[n].Get(), &rtvDesc, rtvIndex);
		bbvCPUHandles[n] = rtvHeap->GetCPUHandle(rtvIndex);
	}

	#pragma endregion



	#pragma region DS

	dsvHeap = make_unique<DSVHeap>(DSV_HEAP_NUM_DESCS);

	if (!dsvHeap->IsValid())
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] DSV 힙 생성 실패");
		return false;
	}

	#pragma endregion



	#pragma region Fence

	hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence));


	fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);

	if (FAILED(hr) || fenceEvent == nullptr)
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 펜스 / 펜스 이벤트 생성 실패");
		return false;
	}

	currentFenceValue = 1;

	for (size_t i = 0; i < FRAME_COUNT; i++)
		frameFenceValues[i] = 0;


	hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&copyFence));

	copyFenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);

	if (FAILED(hr) || copyFenceEvent == nullptr)
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 카피 펜스 / 펜스 이벤트 생성 실패");
		return false;
	}

	copyFenceValue = 0;

	#pragma endregion



	#pragma region RVHeap

	rvHeap = std::make_unique<RVHeapAllocator>(RV_HEAP_NUM_DESCS);

	if (!rvHeap->IsValid())
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 리소스 뷰 힙 생성 실패 (limits.rvDescriptors 확인)");
		return false;
	}

	#pragma endregion
	


	if (!InitShaderCompiler())
		return false;

	if (!InitResource())
		return false;

	if (!InitCanvasLayer())
		return false;

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
	imguiModule = make_unique<ImGuiModule>(*this);
	if (!imguiModule->Init())
	{
		DebugReport(DataHub::RenderReport_Init, L"[ImGui] 준비 실패");
		imguiModule.reset();
		return false;
	}
#endif


	return true;
}

void D3D12Renderer::Finalize()
{
	ThreadAllocator::getInstance().WaitAsync();

	asyncLoadBatch_New = {};
	asyncLoadBatch_Run = {};
	asyncLoadRunning = false;
	asyncLoadDone = false;
	asyncHomeBarrierList.clear();

	if (copyFenceEvent != nullptr)
		CloseHandle(copyFenceEvent);


	if (fence != nullptr)
	{
		for (size_t i = 0; i < FRAME_COUNT; i++)
		{
			WaitGPUProcess();
			cpuFrameIndex = (cpuFrameIndex + 1) % FRAME_COUNT;
		}
	}

	if (fenceEvent != nullptr)
		CloseHandle(fenceEvent);

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
	if (imguiModule)
	{
		imguiModule->Finalize();
		imguiModule.reset();
	}
#endif


	backBufferIndex = 0;
	cpuFrameIndex = 0;
	currentFrameCount = 0;
	layerCount = 0;

	for (size_t i = 0; i < FRAME_COUNT; i++)
	{
		cbArea_Condition[i].reset();
		cbArea_DataBox[i].clear();

		frameFenceValues[i] = 0;
		renderFrames[i] = {};
		renderFrames[i].frameInvalidated = false;

		retiredMeshLists[i].clear();
		retiredTextureLists[i].clear();
		retiredCSBufferLists[i].clear();
		retiredPSOLists[i].clear();
		retiredSTexViewLists[i].clear();
		retiredCTexViewLists[i].clear();
		retiredDynamicLists[i].clear();

		readbackEntryLists[i].clear();
		readbackBuffers[i].Reset();
		readbackBufferSizes[i] = 0;
	}

	cbArea_Light.clear();
	cbArea_ShadowPreset.clear();
	
	retiredCBAreaList.clear();
	dataSlotLUTList.clear();
	dataSlotStampList.clear();
	dataStructuredList.clear();
	readbackReadList.clear();
	

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
	cmdAllocators.reset();
#endif

	rvHeap.reset();

}


void D3D12Renderer::OnResize(int width, int height)
{
	if (width == 0 || height == 0)
	{
		suspended = true;
		return;
	}
	suspended = false;

	
	for (UINT i = 0; i < FRAME_COUNT; i++)
	{
		WaitGPUProcess();
		cpuFrameIndex = (cpuFrameIndex + 1) % FRAME_COUNT;
	}


	for (UINT n = 0; n < FRAME_COUNT; n++)
	{
		backBuffers[n].Reset();

		for (size_t i = 0; i < rtTextureInstantLists[n].size(); i++)
		{
			rvHeap->UnSetSRV(rtSTexInstantLists[n][i].RVHeapIndex);
			rtvHeap->UnSetRTV(rtvInstantLists[n][i].VHeapIndex);
		}
		for (size_t i = 0; i < dsTextureInstantLists[n].size(); i++)
		{
			rvHeap->UnSetSRV(dsSTexInstantLists[n][i].RVHeapIndex);
			dsvHeap->UnSetDSV(dsvInstantLists[n][i].VHeapIndex);
			dsvHeap->UnSetDSV(dsvReadOnlyInstantLists[n][i].VHeapIndex);
		}

		rtTextureInstantLists[n].clear();
		dsTextureInstantLists[n].clear();

		rtSTexInstantLists[n].clear();
		dsSTexInstantLists[n].clear();

		rtvInstantLists[n].clear();
		dsvInstantLists[n].clear();
		dsvReadOnlyInstantLists[n].clear();
	}


	bbWidth = (UINT)width;
	bbHeight = (UINT)height;

	swapChain->ResizeBuffers(FRAME_COUNT, bbWidth, bbHeight, DXGI_FORMAT_R8G8B8A8_UNORM, tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);


	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
	rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

	for (UINT n = 0; n < FRAME_COUNT; n++)
	{
		swapChain->GetBuffer(n, IID_PPV_ARGS(&backBuffers[n]));
		rtvHeap->UpdateRTV(n + 1, backBuffers[n].Get(), &rtvDesc);
	}

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
	if (imguiModule)
		imguiModule->Resize();
#endif
}

void D3D12Renderer::SetVSync(bool enable)
{
	vsync = enable;
}

void D3D12Renderer::SetTuning(const RenderTuning& tuning)
{
	RES_COLLECT_FREQ = tuning.resCollectFreq == 0 ? RenderTuning().resCollectFreq : tuning.resCollectFreq;
	STEX_COLLECT_THRESHOLD = tuning.texCollectThreshold == 0 ? (UINT16)RenderTuning().texCollectThreshold : (UINT16)tuning.texCollectThreshold;
}


void D3D12Renderer::Sketch()
{
	
	PROFILE_START();

	#pragma region UpdateFrameIndex

	backBufferIndex = swapChain->GetCurrentBackBufferIndex();
	cpuFrameIndex = (cpuFrameIndex + 1) % FRAME_COUNT;
	currentFrameCount++;

	#pragma endregion


	auto& renderFrame = renderFrames[cpuFrameIndex];
	renderFrame.frameInvalidated = false;

#if RENDER_REPORT_SEND_MODE == RENDER_REPORT_SEND_ENABLE
	DataHub::RenderReportList.clear();
#endif
	DataHub::AsyncMeshResultList.clear();
	DataHub::AsyncTextureResultList.clear();
	DataHub::AsyncCSBufferResultList.clear();
	DataHub::ReadbackResultList.clear();


	if (!MarkOrBuildSingleTexture(0) || !MarkOrBuildSingleTexture(DEFAULT_TEX_TRANSPARENT) || !MarkOrBuildSingleTexture(DEFAULT_TEX_NONE_SHADOW)
		|| !MarkOrBuildSingleTexture(DEFAULT_TEX_NONE_CUBE) || !MarkOrBuildSingleTexture(DEFAULT_TEX_BRDF_LUT) || !MarkOrBuildSingleTexture(DEFAULT_TEX_NONE_VOLUME))
	{
		DebugReport(DataHub::RenderReport_Limit, L"[STex] 기본 텍스처 뷰 자리 없음 (디스크립터 힙 한도), 이번 프레임 무효");
		renderFrame.frameInvalidated = true;
	}


	UpdateCanvasLayer();

	ReadTransferBox();
	PROFILE_LAP(ProfileSection_ReadTransferBox);


	if (DataHub::flag_updateResources & DataHub::RTBCMD_Release)
		DetachReleaseResource();

	if (currentFrameCount % RES_COLLECT_FREQ == 0)
		CollectManagedResource();
	PROFILE_LAP(ProfileSection_SketchEtc);


	if (renderFrame.frameInvalidated)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[Frame] 무효 프레임 (이번 프레임 그리기 요청 전부 버림)");

		WaitGPUProcess();
		SendReadbackResult();
		readbackReadList.clear();
		ReleaseRetiredResource();
		return;
	}


	SortRenderId();
	PROFILE_LAP(ProfileSection_SortRenderId);


	GetConditionData();
	PROFILE_LAP(ProfileSection_GetConditionData);
	

	GetDataFromSortedId();
	PROFILE_LAP(ProfileSection_GetData);


	WaitGPUProcess();
	PROFILE_LAP(ProfileSection_WaitGPU);


	SendReadbackResult();

	PrepareReadback();
	PROFILE_LAP(ProfileSection_SketchEtc);


	UploadRenderData();
	PROFILE_LAP(ProfileSection_UploadData);


#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
	if (imguiModule)
		imguiModule->Prepare();
#endif

	PROFILE_LAP(ProfileSection_SketchEtc);

}

void D3D12Renderer::Render()
{
	using namespace DataHub;

	auto& renderFrame = renderFrames[cpuFrameIndex];
	const UINT frameIdx = cpuFrameIndex;

	if (suspended || renderFrame.frameInvalidated)
	{
		ClearPassData(renderFrame, layerCount);
		readbackEntryLists[frameIdx].clear();
		ReadReleaseRequest();
		ScheduledReleaseResource();

		return;
	}


	PROFILE_START();

	#pragma region FrameInitialize

	renderCMDAllocators_Master[cpuFrameIndex]->Reset();
	renderCMDList_Master->Reset(renderCMDAllocators_Master[cpuFrameIndex].Get(), nullptr);

	ID3D12GraphicsCommandList* cmd = renderCMDList_Master.Get();

	DX12_RecordState recordState;
	RecordListBegin(cmd, recordState);

	CopyDynamicData(frameIdx);


	const D3D12_GPU_DESCRIPTOR_HANDLE defaultSRHandle = rvHeap->GetGPUHandle(singleTextureList[0].RVHeapIndex);
	const D3D12_GPU_DESCRIPTOR_HANDLE transparentSRHandle = rvHeap->GetGPUHandle(singleTextureList[DEFAULT_TEX_TRANSPARENT].RVHeapIndex);

	static vector<D3D12_RESOURCE_BARRIER> barrierScratch;


	D3D12_GPU_DESCRIPTOR_HANDLE layerResultHandles[RENDER_LAYER_MAX];
	for (size_t l = 0; l < RENDER_LAYER_MAX; l++)
		layerResultHandles[l] = transparentSRHandle;

	for (size_t l = 0; l < layerCount; l++)
	{
		if (renderFrame.layerList[l].compositeTexId == 0)
			layerResultHandles[l] = GetLayerResultHandle(renderFrame.layerList[l], frameIdx);
	}

	#pragma endregion


	#pragma region Layers

#if RENDER_PROFILE_MODE == RENDER_PROFILE_ENABLE
	for (size_t l = 0; l < layerCount; l++)
	{
		const DX12_RenderLayer& layer = renderFrame.layerList[l];

		for (size_t i = 1; i < layer.renderActionList.size(); i++)
		{
			if (layer.renderActionList[i].actionType == DX12_RenderActionType_Draw && layer.renderActionList[i].outputSigId != OUTPUT_SIGNATURE_INVALID)
				PROFILE_COUNT_DRAW(layer.actionSortedRenderDataList[i].size());
		}
	}
#endif

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
	static vector<DX12_RecordSegment> segmentList;
	static vector<vector<D3D12_RESOURCE_BARRIER>> workerBarrierScratchList;
	static vector<ID3D12CommandList*> submitList;

	bool recordThreaded = GetRecordWeight(renderFrame) >= RECORD_THREAD_MIN_WEIGHT;

	if (recordThreaded)
	{
		BuildRecordSegments(renderFrame, RECORD_CHUNK_WEIGHT, segmentList);
		recordThreaded = cmdAllocators->ReserveLists((uint32_t)segmentList.size());
	}

	if (recordThreaded)
	{
		ThreadAllocator& threadAllocator = ThreadAllocator::getInstance();
		const uint32_t workerCount = threadAllocator.Acquire();

		if (workerBarrierScratchList.size() < workerCount)
			workerBarrierScratchList.resize(workerCount);

		cmdAllocators->ResetAllocators(frameIdx);

		threadAllocator.Start((uint32_t)segmentList.size(), [&](uint32_t taskIndex, uint32_t workerIndex)
		{
			ID3D12CommandAllocator* allocator = workerIndex == 0 ? renderCMDAllocators_Master[frameIdx].Get() : cmdAllocators->GetAllocator(workerIndex - 1, frameIdx);
			ID3D12GraphicsCommandList* list = cmdAllocators->GetList(taskIndex);

			DX12_RecordState state;
			list->Reset(allocator, nullptr);
			RecordListBegin(list, state);
			if (taskIndex == 0)
				RecordDynamicCopies(list, frameIdx);
			RecordSegment(list, state, segmentList[taskIndex], frameIdx, workerBarrierScratchList[workerIndex]);
			list->Close();
		});
	}
	else
#endif
	{
		RecordDynamicCopies(cmd, frameIdx);

		for (size_t l = 0; l < layerCount; l++)
		{
			DX12_RecordSegment segment = {};
			segment.layerIndex = (uint16_t)l;
			segment.actionBegin = 1;
			segment.actionEnd = (uint16_t)renderFrame.layerList[l].renderActionList.size();
			segment.flags = RecordSegmentFlag_LayerEnd;

			RecordSegment(cmd, recordState, segment, frameIdx, barrierScratch);
		}
	}

	#pragma endregion


	#pragma region Composite

	PROFILE_MARK_BEGIN(cmd, L"Composite");
	auto RTresBar = CD3DX12_RESOURCE_BARRIER::Transition(
		backBuffers[backBufferIndex].Get(),
		D3D12_RESOURCE_STATE_PRESENT,
		D3D12_RESOURCE_STATE_RENDER_TARGET
	);
	cmd->ResourceBarrier(1, &RTresBar);

	cmd->OMSetRenderTargets(1, &bbvCPUHandles[backBufferIndex], FALSE, nullptr);

	const D3D12_VIEWPORT fullViewport = { 0.0f, 0.0f, (float)bbWidth, (float)bbHeight, 0.0f, 1.0f };
	const D3D12_RECT fullScissor = { 0, 0, (LONG)bbWidth, (LONG)bbHeight };
	cmd->RSSetViewports(1, &fullViewport);
	cmd->RSSetScissorRects(1, &fullScissor);

	if (layerCount > 0)
	{
		if (recordState.boundTopology != D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST)
			cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		cmd->SetPipelineState(compositePSO.Get());

		for (size_t s = 0; s < RENDER_TARGET_MAX; s++)
		{
			const D3D12_GPU_DESCRIPTOR_HANDLE handle = s < layerCount ? layerResultHandles[s] : defaultSRHandle;
			if (handle.ptr != recordState.boundSRs[s].ptr)
				cmd->SetGraphicsRootDescriptorTable((UINT)(RootParam_InstantSR0 + s), handle);
		}

		const float compositeConstants[4] = { (float)layerCount, 0.0f, 0.0f, 0.0f };
		cmd->SetGraphicsRoot32BitConstants(RootParam_Constants, 4, compositeConstants, 0);

		cmd->DrawInstanced(3, 1, 0, 0);
	}
	else
	{
		static const float bgColor[] = {0.0f, 0.1f, 0.2f, 1.0f};
		cmd->ClearRenderTargetView(bbvCPUHandles[backBufferIndex], bgColor, 0, nullptr);
	}

#if RENDER_IMGUI_MODE == RENDER_IMGUI_ENABLE
	if (imguiModule)
		imguiModule->Record(cmd, frameIdx);
#endif

	PROFILE_MARK_END(cmd);

	#pragma endregion


	#pragma region Readback

	const auto& readbackList = readbackEntryLists[frameIdx];

	for (size_t i = 0; i < readbackList.size(); i++)
	{
		const DX12_ReadbackEntry& entry = readbackList[i];
		ID3D12Resource* srcTex = textureList[entry.texId].Tex.Get();

		auto readbackBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(srcTex, entry.homeState, D3D12_RESOURCE_STATE_COPY_SOURCE);
		cmd->ResourceBarrier(1, &readbackBeginBar);

		const CD3DX12_TEXTURE_COPY_LOCATION copyDst(readbackBuffers[frameIdx].Get(), entry.footprint);
		const CD3DX12_TEXTURE_COPY_LOCATION copySrc(srcTex, 0);
		cmd->CopyTextureRegion(&copyDst, 0, 0, 0, &copySrc, nullptr);

		auto readbackEndBar = CD3DX12_RESOURCE_BARRIER::Transition(srcTex, D3D12_RESOURCE_STATE_COPY_SOURCE, entry.homeState);
		cmd->ResourceBarrier(1, &readbackEndBar);
	}

	#pragma endregion


	#pragma region FramePresent

	auto PTresBar = CD3DX12_RESOURCE_BARRIER::Transition(
		backBuffers[backBufferIndex].Get(),
		D3D12_RESOURCE_STATE_RENDER_TARGET,
		D3D12_RESOURCE_STATE_PRESENT
	);
	cmd->ResourceBarrier(1, &PTresBar);

	cmd->Close();

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
	if (recordThreaded)
	{
		ThreadAllocator::getInstance().Wait();
		ThreadAllocator::getInstance().Release();

		submitList.clear();
		for (size_t s = 0; s < segmentList.size(); s++)
			submitList.push_back(cmdAllocators->GetList((uint32_t)s));
		submitList.push_back(renderCMDList_Master.Get());
		PROFILE_LAP(ProfileSection_Record);

		renderCMDQueue->ExecuteCommandLists((UINT)submitList.size(), submitList.data());
	}
	else
#endif
	{
		PROFILE_LAP(ProfileSection_Record);

		ID3D12CommandList* cmdLists[] = {renderCMDList_Master.Get()};
		renderCMDQueue->ExecuteCommandLists(1, cmdLists);
	}
	PROFILE_LAP(ProfileSection_Execute);

	pendingDynamicTextureList.clear();
	pendingDynamicMeshList.clear();
	pendingDynamicCSBufferList.clear();
	asyncHomeBarrierList.clear();

	if (vsync)
		swapChain->Present(1, 0);
	else
		swapChain->Present(0, tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0);

	SignalFence();

	#pragma endregion

	PROFILE_LAP(ProfileSection_Present);


	#pragma region ClearPassData

	ClearPassData(renderFrame, layerCount);

	#pragma endregion


	#pragma region ScheduledProcess

	ReadReleaseRequest();

	ScheduledReleaseResource();

	PROFILE_LAP(ProfileSection_Release);
	PROFILE_FRAME_END();

	#pragma endregion
}

#pragma endregion



#pragma region SketchCall

void D3D12Renderer::SortRenderId()
{
	using namespace DataHub;

	auto& renderFrame = renderFrames[cpuFrameIndex];
	static vector<DX12_RenderRequestProxy> sortScratch;

	for (size_t l = 0; l < layerCount; l++)
	{
		auto& layer = renderFrame.layerList[l];

		for (size_t i = 1; i < layer.actionRenderRequestList.size(); i++)
		{
			auto& proxyList = layer.actionRenderRequestList[i];
			auto& action = layer.renderActionList[i];

			RenderIdProvider* provider = GetRenderIdProvider(action.renderIdType);

			bool isAscending = provider->IsAscendingSort();

			RadixSortRenderKeys(proxyList, sortScratch, isAscending);

			if (action.actionType == DX12_RenderActionType_Compute)
			{
				if (GetComputePSO((ShaderID)(proxyList[0].renderId >> 48)) == nullptr)
					proxyList[0].renderId &= ~((RenderID)0xFFFF << 48);
				continue;
			}

			if (action.outputSigId == OUTPUT_SIGNATURE_INVALID)
				continue;

			if (action.actionType == DX12_RenderActionType_Builtin)
			{
				BuildPSOVariant(SKYBOX_PASS_PSOID, action.outputSigId);
				BuildPSOVariant(BG_PASS_PSOID, action.outputSigId);
				continue;
			}


			RenderId_ParseFlag psoFlag, cTexFlag, sTexFlag, instFlag;

			const uint64_t PSOMASK = provider->GetDrawPropIdMask(psoFlag);
			const uint64_t CTEXMASK = provider->GetTexPropIdMask(cTexFlag);
			const uint64_t STEXMASK = provider->GetTexIdMask(sTexFlag);
			const uint64_t INSTMASK = provider->GetInstanceCountMask(instFlag);
			
			const int PSOSHIFT = PSOMASK ? countr_zero(PSOMASK) : 0;
			const int CTEXSHIFT = CTEXMASK ? countr_zero(CTEXMASK) : 0;
			const int STEXSHIFT = STEXMASK ? countr_zero(STEXMASK) : 0;
			
			const bool usePSO = (psoFlag == RenderId_ParseFlag_OK) && PSOMASK != 0;
			const bool useCTex = (cTexFlag == RenderId_ParseFlag_OK) && CTEXMASK != 0;
			const bool useSTex = (sTexFlag == RenderId_ParseFlag_OK) && STEXMASK != 0;
			const bool badInstSlot = (instFlag == RenderId_ParseFlag_OnHanded) && (INSTMASK >= DRAWREQ_DATABOX_MAX || action.dataTids[INSTMASK] != 0);

			const bool badTexFlags = useCTex && useSTex;

			if (badInstSlot)
				DebugReport(RenderReport_Contract, L"[Instance] 인스턴스 수 칸이 범위 밖이거나 데이터 타입이 있는 칸 (액션의 드로우 전부 무시)");
			if (badTexFlags)
				DebugReport(RenderReport_Contract, L"[RenderId] 프로바이더가 texProp 과 tex 를 둘 다 OK 로 줌 (액션의 드로우 전부 무시)");

			if (!usePSO || badInstSlot || badTexFlags)
			{
				for (auto& proxy : proxyList)
					proxy.renderId &= ~PSOMASK;
				continue;
			}

			if (action.actionType == DX12_RenderActionType_Edit && useCTex)
			{
				const CTexID cTexId = (CTexID)((proxyList[0].renderId & CTEXMASK) >> CTEXSHIFT);

				if (cTexId >= combinedTextureList.size() || (cTexId < releaseCTexIdMask.size() && releaseCTexIdMask[cTexId]))
				{
					DebugReport(RenderReport_Contract, L"[CTex] 에딧 액션 texProp 범위 밖 / 해제 예정 (0 으로)");
					proxyList[0].renderId &= ~CTEXMASK;
				}
			}

			PSOID prevPsoId = 0;
			STexID prevSTexId = 0xFFFF;
			bool prevPsoValid = false;
			bool prevSTexValid = false;

			#if RENDER_DEBUG_CHECK
			bool hazardReported = false;
			CTexID prevCTexId = 0xFFFF;
			bool prevCTexValid = false;
			PSOID typePsoId = 0;
			CTexID typeCTexId = 0xFFFF;
			bool typeValid = true;

			auto isWriteTarget = [&action](TexID texId) -> bool
			{
				if (texId == 0)
					return false;
				for (uint8_t s = 0; s < INSTANT_SLOT_MAX; s++)
				{
					if (s == INSTANT_SLOT_DS && action.dsReadOnly)
						continue;
					if (OutTexId(action, s) == texId)
						return true;
				}
				return false;
			};
			#endif

			for (auto& proxy : proxyList)
			{
				const PSOID psoId = (PSOID)((proxy.renderId & PSOMASK) >> PSOSHIFT);

				if (psoId != prevPsoId)
				{
					prevPsoId = psoId;
					prevPsoValid = false;

					if (psoId != 0 && psoId < psoGeneratorList.size() && psoGeneratorList[psoId].psoBody.VSId != 0)
					{
						BuildPSOVariant(psoId, action.outputSigId);
						prevPsoValid = psoGeneratorList[psoId].psoVariants[action.outputSigId] != nullptr;
					}
					else if (psoId != 0)
						DebugReport(RenderReport_Contract, L"[PSO] 요청 drawProp 범위 밖 / 빈 칸 (드로우 무시)");

					#if RENDER_DEBUG_CHECK
					if (prevPsoValid && psoId < releasePSOIdMask.size() && releasePSOIdMask[psoId])
					{
						DebugReport(RenderReport_Contract, L"[PSO] 해제 예정 drawProp (드로우 무시)");
						prevPsoValid = false;
					}
					#endif
				}
				if (!prevPsoValid)
				{
					proxy.renderId &= ~PSOMASK;
					continue;
				}

				if (useSTex)
				{
					const STexID sTexId = (STexID)((proxy.renderId & STEXMASK) >> STEXSHIFT);

					if (sTexId != prevSTexId)
					{
						prevSTexId = sTexId;
						prevSTexValid = sTexId < textureList.size();

						if (!prevSTexValid)
							DebugReport(RenderReport_Contract, L"[Tex] 요청 texId 범위 밖 (0 으로)");

						#if RENDER_DEBUG_CHECK
						if (prevSTexValid && sTexId < releaseTexIdMask.size() && releaseTexIdMask[sTexId])
						{
							DebugReport(RenderReport_Contract, L"[Tex] 해제 예정 텍스처 (0 으로)");
							prevSTexValid = false;
						}
						else if (prevSTexValid && !hazardReported && isWriteTarget(sTexId))
						{
							DebugReport(RenderReport_Contract, L"[WTex] 액션이 쓰는 텍스처를 같은 액션의 드로우가 읽음 (STex)");
							hazardReported = true;
						}
						#endif

						if (prevSTexValid)
							prevSTexValid = MarkOrBuildSingleTexture(sTexId);
					}
					if (!prevSTexValid)
						proxy.renderId &= ~STEXMASK;
				}

				#if RENDER_DEBUG_CHECK
				if (useCTex)
				{
					const CTexID cTexId = (CTexID)((proxy.renderId & CTEXMASK) >> CTEXSHIFT);

					if (cTexId != prevCTexId)
					{
						prevCTexId = cTexId;
						prevCTexValid = true;

						if (cTexId >= combinedTextureList.size())
						{
							DebugReport(RenderReport_Contract, L"[CTex] 요청 texPropId 범위 밖 (0 으로)");
							prevCTexValid = false;
						}
						else if (cTexId < releaseCTexIdMask.size() && releaseCTexIdMask[cTexId])
						{
							DebugReport(RenderReport_Contract, L"[CTex] 해제 예정 texProp (0 으로)");
							prevCTexValid = false;
						}
						else if (!hazardReported)
						{
							for (size_t s = 0; s < CTEX_COMBINED_SIZE; s++)
							{
								if (isWriteTarget(combinedTextureBodyList[cTexId].texId[s]))
								{
									DebugReport(RenderReport_Contract, L"[WTex] 액션이 쓰는 텍스처를 같은 액션의 드로우가 읽음 (CTex)");
									hazardReported = true;
									break;
								}
							}
						}
					}
					if (!prevCTexValid)
						proxy.renderId &= ~CTEXMASK;

					const CTexID usedCTexId = (CTexID)((proxy.renderId & CTEXMASK) >> CTEXSHIFT);

					if (psoId != typePsoId || usedCTexId != typeCTexId)
					{
						typePsoId = psoId;
						typeCTexId = usedCTexId;
						typeValid = CheckTextureTypes(psoId, action.outputSigId, usedCTexId);

						if (!typeValid)
							DebugReport(RenderReport_Contract, L"[CTex] texProp 칸의 텍스처 종류가 셰이더 선언과 다름 (2D / 큐브 / 3D / 배열, 드로우 무시)");
					}
					if (!typeValid)
						proxy.renderId &= ~PSOMASK;
				}
				#endif
			}
		}
	}


}

void D3D12Renderer::GetConditionData()
{
	using namespace DataHub;

	auto& renderFrame = renderFrames[cpuFrameIndex];

	auto& cbLight = cbArea_Light[cpuFrameIndex];
	auto& cbShadowPreset = cbArea_ShadowPreset[cpuFrameIndex];

	cbLight.ReserveArea(layerCount, retiredCBAreaList);
	cbShadowPreset.ReserveArea(layerCount, retiredCBAreaList);

	DataBox_RenderLight lightPack[RENDER_LIGHT_MAX];
	DataBox_RenderShadowPreset shadowPresetPack[RENDER_SHADOW_PRESET_MAX];

	const size_t lightCount = RenderLightList.size();
	const size_t shadowPresetCount = RenderShadowPresetList.size();


	for (size_t i = 0; i < layerCount; i++)
	{
		auto& layer = renderFrame.layerList[i];


		cbArea_Condition[cpuFrameIndex]->SetCBData(
			layer.conditionRenderData,
			LayerList[i].condition
		);

		for (size_t j = 0; j < RENDER_LIGHT_MAX; j++)
		{
			const DataBoxID lightId = LayerList[i].lights[j];

			if (lightId < lightCount)
				lightPack[j] = RenderLightList[lightId];
			else
				lightPack[j].type = 0;
		}

		cbLight.SetCBData(layer.lightRenderData, lightPack);

		for (size_t j = 0; j < RENDER_SHADOW_PRESET_MAX; j++)
		{
			const DataBoxID presetId = LayerList[i].shadowPresets[j];

			if (presetId < shadowPresetCount)
				shadowPresetPack[j] = RenderShadowPresetList[presetId];
			else
				memset(&shadowPresetPack[j], 0, sizeof(DataBox_RenderShadowPreset));
		}

		cbShadowPreset.SetCBData(layer.shadowPresetRenderData, shadowPresetPack);
	}
}

void D3D12Renderer::GetDataFromSortedId()
{
	using namespace DataHub;

	auto& renderFrame = renderFrames[cpuFrameIndex];
	auto& cbAreaList = cbArea_DataBox[cpuFrameIndex];


	#pragma region CountPass

	static vector<uint32_t> tidCountList;
	tidCountList.assign(cbAreaList.size(), 0);

	const uint32_t cbAreaCount = (uint32_t)cbAreaList.size();

	for (size_t l = 0; l < layerCount; l++)
	{
		auto& layer = renderFrame.layerList[l];

		if (layer.layerDataTid >= cbAreaCount)
		{
			DebugReport(RenderReport_Contract, L"[GetData] 레이어 데이터 tid 에 cbArea 없음 (렌더러 Init 뒤 등록된 타입, 무시됨)");
			layer.layerDataTid = 0;
		}
		else if (layer.layerDataTid != 0 && DataBoxCustomizer::GetProvider(layer.layerDataTid)->size == 0)
		{
			DebugReport(RenderReport_Contract, L"[GetData] 레이어 데이터 타입에 데이터가 하나도 없음 (0번 빈 데이터조차, 무시됨)");
			layer.layerDataTid = 0;
		}

		if (layer.layerDataTid != 0)
			tidCountList[layer.layerDataTid]++;

		for (size_t i = 1; i < layer.renderActionList.size(); i++)
		{
			auto& action = layer.renderActionList[i];

			if (action.actionDataTid >= cbAreaCount)
			{
				DebugReport(RenderReport_Contract, L"[GetData] 액션 데이터 tid 에 cbArea 없음 (렌더러 Init 뒤 등록된 타입, 무시됨)");
				action.actionDataTid = 0;
			}
			else if (action.actionDataTid != 0 && DataBoxCustomizer::GetProvider(action.actionDataTid)->size == 0)
			{
				DebugReport(RenderReport_Contract, L"[GetData] 액션 데이터 타입에 데이터가 하나도 없음 (0번 빈 데이터조차, 무시됨)");
				action.actionDataTid = 0;
			}

			if (action.actionDataTid != 0)
				tidCountList[action.actionDataTid]++;


			if (action.actionType == DX12_RenderActionType_Builtin)
				continue;


			const uint32_t drawCount = (uint32_t)layer.actionRenderRequestList[i].size();

			for (size_t k = 0; k < DRAWREQ_DATABOX_MAX; k++)
			{
				if (action.dataTids[k] == DataBoxType_CSBuffer)
					continue;

				if (action.dataTids[k] >= cbAreaCount)
				{
					DebugReport(RenderReport_Contract, L"[GetData] 드로우 데이터 칸 tid 에 cbArea 없음 (렌더러 Init 뒤 등록된 타입, 칸 무시됨)");
					action.dataTids[k] = 0;
				}
				if (action.dataTids[k] != 0)
					tidCountList[action.dataTids[k]] += drawCount;
			}
		}
	}

	for (size_t tid = 0; tid < cbAreaList.size(); tid++)
	{
		if (tidCountList[tid] == 0)
			continue;

		const uint32_t dataCount = DataBoxCustomizer::GetProvider((DataBoxTID)tid)->size;
		const uint32_t reserveCount = tidCountList[tid] < dataCount ? tidCountList[tid] : dataCount;

		cbAreaList[tid].ReserveArea(reserveCount, retiredCBAreaList);

		if (dataSlotLUTList[tid].size() < dataCount)
		{
			dataSlotLUTList[tid].resize(dataCount, 0);
			dataSlotStampList[tid].resize(dataCount, 0);
		}
	}

	#pragma endregion


	#pragma region FillPass

	const uint32_t frameStamp = (uint32_t)currentFrameCount;

	#if RENDER_DEBUG_CHECK
	static vector<vector<RenderReport>> workerReportList;
#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
	workerReportList.resize(ThreadAllocator::getInstance().GetWorkerCount());
#else
	workerReportList.resize(1);
#endif
	#endif

	for (size_t l = 0; l < layerCount; l++)
	{
		auto& layer = renderFrame.layerList[l];


		if (layer.layerDataTid != 0)
		{
			const DataBoxTID tid = layer.layerDataTid;
			IDtBProvider* provider = DataBoxCustomizer::GetProvider(tid);

			DataBoxID id = LayerList[l].layerDataBoxId;
			if (id >= provider->size)
			{
				DebugReport(RenderReport_Contract, L"[GetData] 레이어 데이터 id 범위 밖 (0번 빈 데이터로)");
				id = 0;
			}

			if (dataSlotStampList[tid][id] == frameStamp)
				layer.layerRenderData.CBAreaIndex = dataSlotLUTList[tid][id];
			else
			{
				cbAreaList[tid].SetCBData(layer.layerRenderData, provider->GetData(id));
				dataSlotLUTList[tid][id] = layer.layerRenderData.CBAreaIndex;
				dataSlotStampList[tid][id] = frameStamp;
			}
		}


		for (size_t i = 1; i < layer.renderActionList.size(); i++)
		{
			auto& action = layer.renderActionList[i];


			if (action.actionDataTid != 0)
			{
				const DataBoxTID tid = action.actionDataTid;
				IDtBProvider* provider = DataBoxCustomizer::GetProvider(tid);

				DataBoxID id = GetActionSource(LayerList[l], layer.renderActionNodeList[i].actionId).actionDataBoxId;
				if (id >= provider->size)
				{
					DebugReport(RenderReport_Contract, L"[GetData] 액션 데이터 id 범위 밖 (0번 빈 데이터로)");
					id = 0;
				}

				if (dataSlotStampList[tid][id] == frameStamp)
					action.actionRenderData.CBAreaIndex = dataSlotLUTList[tid][id];
				else
				{
					cbAreaList[tid].SetCBData(action.actionRenderData, provider->GetData(id));
					dataSlotLUTList[tid][id] = action.actionRenderData.CBAreaIndex;
					dataSlotStampList[tid][id] = frameStamp;
				}
			}

			if (action.actionType == DX12_RenderActionType_Edit || action.actionType == DX12_RenderActionType_Compute)
			{
				const RTB_Action& extSrc = GetActionSource(LayerList[l], layer.renderActionNodeList[i].actionId);
				const DataBoxID* extIds = nullptr;

				if (action.actionType == DX12_RenderActionType_Edit)
					extIds = ((const RTB_ActionEdit&)extSrc).extDataBoxIds.data();
				else
					extIds = ((const RTB_ActionCompute&)extSrc).extDataBoxIds.data();

				DX12_RenderDrawData& extData = layer.actionSortedRenderDataList[i][0];

				for (size_t k = 0; k < DRAWREQ_DATABOX_MAX; k++)
				{
					const DataBoxTID tid = action.dataTids[k];
					if (tid == 0)
						continue;

					DataBoxID id = extIds[k];

					if (tid == DataBoxType_CSBuffer)
					{
						if (id >= csBufferList.size() || (id < releaseCSBufferIdMask.size() && releaseCSBufferIdMask[id]))
						{
							DebugReport(RenderReport_Contract, L"[GetData] 확장 칸 컴퓨트 버퍼 id 범위 밖이거나 해제 예정 (더미 버퍼로)");
							id = 0;
						}
						else if (id < csBufferLoadingMask.size() && csBufferLoadingMask[id])
							id = 0;
						extData.datas[k].CBAreaIndex = id;
						continue;
					}

					IDtBProvider* provider = DataBoxCustomizer::GetProvider(tid);

					if (provider->size == 0)
					{
						DebugReport(RenderReport_Contract, L"[GetData] 확장 칸 데이터박스 타입에 데이터가 하나도 없음 (0번 빈 데이터조차, 칸 비활성)");
						action.dataTids[k] = 0;
						continue;
					}
					if (id >= provider->size)
					{
						DebugReport(RenderReport_Contract, L"[GetData] 확장 칸 데이터 id 범위 밖 (0번 빈 데이터로)");
						id = 0;
					}

					if (dataSlotStampList[tid][id] == frameStamp)
						extData.datas[k].CBAreaIndex = dataSlotLUTList[tid][id];
					else
					{
						cbAreaList[tid].SetCBData(extData.datas[k], provider->GetData(id));
						dataSlotLUTList[tid][id] = extData.datas[k].CBAreaIndex;
						dataSlotStampList[tid][id] = frameStamp;
					}
				}
				continue;
			}

			if (action.actionType != DX12_RenderActionType_Draw)
				continue;


			auto& proxyList = layer.actionRenderRequestList[i];
			auto& sortedList = layer.actionSortedRenderDataList[i];

			const size_t drawCount = proxyList.size();
			if (drawCount == 0)
				continue;

			const RTB_ActionDraw& srcAction = static_cast<const RTB_ActionDraw&>(GetActionSource(LayerList[l], layer.renderActionNodeList[i].actionId));
			const std::vector<RTB_DrawRequest>& reqList = srcAction.drawReqList;

			RenderIdProvider* idProvider = GetRenderIdProvider(action.renderIdType);

			RenderId_ParseFlag psoFlag;
			const uint64_t PSOMASK = idProvider->GetDrawPropIdMask(psoFlag);

			#if RENDER_DEBUG_CHECK
			RenderId_ParseFlag instFlag;
			const uint64_t INSTMASK = idProvider->GetInstanceCountMask(instFlag);
			
			const int PSOSHIFT = PSOMASK ? countr_zero(PSOMASK) : 0;
			const int INSTSHIFT = INSTMASK ? countr_zero(INSTMASK) : 0;

			const bool useInstBit = (instFlag == RenderId_ParseFlag_OK) && INSTMASK != 0;
			const bool useInstSlot = (instFlag == RenderId_ParseFlag_OnHanded);
			#endif

			size_t headerChunk = drawCount;

			auto fillHeader = [&](uint32_t taskIndex, uint32_t workerIndex)
			{
				const size_t begin = (size_t)taskIndex * headerChunk;
				const size_t end = begin + headerChunk < drawCount ? begin + headerChunk : drawCount;

				#if RENDER_DEBUG_CHECK
				vector<RenderReport>& reportList = workerReportList[workerIndex];
				#endif

				for (size_t j = begin; j < end; j++)
				{
					const RTB_DrawRequest& req = reqList[proxyList[j].requestIdx];
					DX12_RenderDrawData& sorted = sortedList[j];

					sorted.renderId = proxyList[j].renderId;
					sorted.meshId = req.meshId;
					sorted.subMeshId = req.subMeshId;
					for (size_t k = 0; k < DRAWREQ_DATABOX_MAX; k++)
						sorted.datas[k].CBAreaIndex = req.dataBoxIds[k];

					#if RENDER_DEBUG_CHECK
					const PSOID psoId = (PSOID)((sorted.renderId & PSOMASK) >> PSOSHIFT);

					if (psoId != 0 && sorted.meshId >= meshList.size())
					{
						reportList.push_back({ RenderReport_Contract, L"[Mesh] 요청 meshId 범위 밖 (드로우 무시)" });
						sorted.renderId &= ~PSOMASK;
					}
					else if (psoId != 0 && sorted.meshId < releaseMeshIdMask.size() && releaseMeshIdMask[sorted.meshId])
					{
						reportList.push_back({ RenderReport_Contract, L"[Mesh] 해제 예정 메쉬 (드로우 무시)" });
						sorted.renderId &= ~PSOMASK;
					}
					else if (psoId != 0 && csRefList_Mesh[sorted.meshId] != 0
						&& csRefList_Mesh[sorted.meshId] < csBufferLoadingMask.size() && csBufferLoadingMask[csRefList_Mesh[sorted.meshId]])
					{
						reportList.push_back({ RenderReport_Contract, L"[Mesh] 링크된 컴퓨트 버퍼가 비동기 로딩 중 (드로우 무시)" });
						sorted.renderId &= ~PSOMASK;
					}
					else if (psoId != 0 && meshList[sorted.meshId].vertexType < psoGeneratorList[psoId].psoBody.vertexType)
					{
						reportList.push_back({ RenderReport_Contract, L"[Mesh] 메쉬 정점 타입이 PSO 정점 타입보다 작음 (stride 너머 읽기, 드로우 무시)" });
						sorted.renderId &= ~PSOMASK;
					}
					else if (psoId != 0 && sorted.subMeshId >= meshViewList[sorted.meshId].subMeshes.size())
					{
						reportList.push_back({ RenderReport_Contract, L"[Mesh] subMeshId 범위 밖 (드로우 무시)" });
						sorted.renderId &= ~PSOMASK;
					}
					#endif
				}
			};

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
			if (drawCount >= GETDATA_THREAD_MIN_DRAW)
			{
				headerChunk = GETDATA_CHUNK_DRAW;

				ThreadAllocator& threadAllocator = ThreadAllocator::getInstance();
				threadAllocator.Acquire();
				threadAllocator.Start((uint32_t)((drawCount + headerChunk - 1) / headerChunk), fillHeader);
				threadAllocator.Wait();
				threadAllocator.Release();
			}
			else
#endif
			{
				fillHeader(0, 0);
			}

			#if RENDER_DEBUG_CHECK
			for (size_t w = 0; w < workerReportList.size(); w++)
			{
				for (size_t r = 0; r < workerReportList[w].size(); r++)
					DebugReport(workerReportList[w][r].kind, workerReportList[w][r].msg);
				workerReportList[w].clear();
			}
			#endif

			for (size_t k = 0; k < DRAWREQ_DATABOX_MAX; k++)
			{
				const DataBoxTID tid = action.dataTids[k];
				if (tid == 0)
					continue;

				if (tid == DataBoxType_CSBuffer)
				{
					for (size_t j = 0; j < drawCount; j++)
					{
						DX12_RenderDrawData& sorted = sortedList[j];
						if ((sorted.renderId & PSOMASK) == 0)
							continue;

						const uint32_t id = sorted.datas[k].CBAreaIndex;
						bool valid = id < csBufferList.size();

						if (!valid)
							DebugReport(RenderReport_Contract, L"[GetData] 컴퓨트 버퍼 칸 id 범위 밖 (드로우 무시)");

						if (valid && id < csBufferLoadingMask.size() && csBufferLoadingMask[id])
							valid = false;

						#if RENDER_DEBUG_CHECK
						uint32_t instanceCount = 0;

						if (useInstBit)
							instanceCount = (uint32_t)((sorted.renderId & INSTMASK) >> INSTSHIFT);
						else if (useInstSlot)
							instanceCount = sorted.datas[INSTMASK].CBAreaIndex;

						if (valid && id < releaseCSBufferIdMask.size() && releaseCSBufferIdMask[id])
						{
							DebugReport(RenderReport_Contract, L"[GetData] 컴퓨트 버퍼 칸 id 해제 예정 (드로우 무시)");
							valid = false;
						}
						else if (valid && id != 0 && instanceCount > csBufferList[id].count)
						{
							DebugReport(RenderReport_Contract, L"[Instance] 인스턴스 수가 컴퓨트 버퍼 원소 수보다 큼 (드로우 무시)");
							valid = false;
						}
						#endif

						if (!valid)
							sorted.renderId &= ~PSOMASK;
					}
					continue;
				}

				IDtBProvider* provider = DataBoxCustomizer::GetProvider(tid);

				const uint32_t dataCount = provider->size;
				if (dataCount == 0)
				{
					DebugReport(RenderReport_Contract, L"[GetData] 데이터박스 타입에 데이터가 하나도 없음 (0번 빈 데이터조차, 칸 비활성)");
					action.dataTids[k] = 0;
					continue;
				}

				const uint8_t* dataBase = (const uint8_t*)provider->data;
				const size_t dataStride = provider->sizeofType;
				CBAreaRaw& cbArea = cbAreaList[tid];
				uint32_t* slotLUT = dataSlotLUTList[tid].data();
				uint32_t* slotStamp = dataSlotStampList[tid].data();

				for (size_t j = 0; j < drawCount; j++)
				{
					DX12_RenderData& slot = sortedList[j].datas[k];

					uint32_t id = slot.CBAreaIndex;
					
					if (id >= dataCount)
					{
						DebugReport(RenderReport_Contract, L"[GetData] 드로우 데이터 id 범위 밖 (드로우 무시)");
						sortedList[j].renderId &= ~PSOMASK;
						id = 0;
					}

					if (slotStamp[id] == frameStamp)
						slot.CBAreaIndex = slotLUT[id];
					else
					{
						cbArea.SetCBData(slot, dataBase + (size_t)id * dataStride);
						slotLUT[id] = slot.CBAreaIndex;
						slotStamp[id] = frameStamp;
					}
				}
			}
		}


	}

	#pragma endregion
}

void D3D12Renderer::UploadRenderData()
{	
	retiredCBAreaList.clear();
	ReleaseRetiredResource();


	cbArea_Condition[cpuFrameIndex]->FlushCB();
	cbArea_Light[cpuFrameIndex].FlushCB();
	cbArea_ShadowPreset[cpuFrameIndex].FlushCB();

	auto& cbAreas = cbArea_DataBox[cpuFrameIndex];
	for (size_t tid = 0; tid < cbAreas.size(); tid++)
	{
		if (cbAreas[tid].GetCount() > 0)
			cbAreas[tid].FlushCB();
	}
}


void D3D12Renderer::SendReadbackResult()
{
	auto& entryList = readbackEntryLists[cpuFrameIndex];
	if (entryList.empty())
		return;

	void* mapped = nullptr;
	if (FAILED(readbackBuffers[cpuFrameIndex]->Map(0, nullptr, &mapped)))
	{
		DebugReport(DataHub::RenderReport_Limit, L"[Readback] 리드백 버퍼 Map 실패 (결과 버림)");
		entryList.clear();
		return;
	}

	for (size_t i = 0; i < entryList.size(); i++)
	{
		const DX12_ReadbackEntry& entry = entryList[i];
		const size_t rowSize = (size_t)entry.rowSize;
		const size_t rowPitch = (size_t)entry.footprint.Footprint.RowPitch;
		const std::byte* src = (const std::byte*)mapped + entry.footprint.Offset;

		DataHub::STB_ReadbackTexture result;
		result.texId = entry.texId;
		result.width = entry.footprint.Footprint.Width;
		result.height = entry.footprint.Footprint.Height;
		result.rawData.resize(rowSize * entry.rowCount);

		for (UINT y = 0; y < entry.rowCount; y++)
			memcpy(result.rawData.data() + (size_t)y * rowSize, src + (size_t)y * rowPitch, rowSize);

		DataHub::ReadbackResultList.push_back(std::move(result));
	}

	const D3D12_RANGE noWrite = { 0, 0 };
	readbackBuffers[cpuFrameIndex]->Unmap(0, &noWrite);

	entryList.clear();
}

void D3D12Renderer::PrepareReadback()
{
	auto& entryList = readbackEntryLists[cpuFrameIndex];
	entryList.swap(readbackReadList);
	readbackReadList.clear();

	if (entryList.empty() || readbackReadSize <= readbackBufferSizes[cpuFrameIndex])
		return;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const CD3DX12_HEAP_PROPERTIES READBACK_HEAP_PROPS(D3D12_HEAP_TYPE_READBACK);
	const auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(readbackReadSize);

	readbackBuffers[cpuFrameIndex].Reset();
	readbackBufferSizes[cpuFrameIndex] = 0;

	if (FAILED(device->CreateCommittedResource(&READBACK_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readbackBuffers[cpuFrameIndex]))))
	{
		DebugReport(DataHub::RenderReport_Limit, L"[Readback] 리드백 버퍼 할당 실패 (이번 프레임 요청 버림)");
		entryList.clear();
		return;
	}

	readbackBufferSizes[cpuFrameIndex] = readbackReadSize;
}

#pragma endregion



#pragma region RenderCall

#if RENDER_THREAD_MODE == RENDER_THREAD_ENABLE
inline static uint32_t GetActionRecordWeight(const DX12_RenderLayer& layer, size_t actionIdx)
{
	const DX12_RenderAction& action = layer.renderActionList[actionIdx];

	if (action.actionType != DX12_RenderActionType_Draw || action.outputSigId == OUTPUT_SIGNATURE_INVALID)
		return 1;

	const uint32_t drawCount = (uint32_t)layer.actionSortedRenderDataList[actionIdx].size();

	return drawCount > 0 ? drawCount : 1;
}

uint32_t D3D12Renderer::GetRecordWeight(const DX12_RenderFrame& renderFrame)
{
	uint32_t weight = 0;

	for (size_t l = 0; l < layerCount; l++)
	{
		const DX12_RenderLayer& layer = renderFrame.layerList[l];

		for (size_t i = 1; i < layer.renderActionList.size(); i++)
			weight += GetActionRecordWeight(layer, i);
	}

	return weight;
}

void D3D12Renderer::BuildRecordSegments(const DX12_RenderFrame& renderFrame, uint32_t chunkWeight, vector<DX12_RecordSegment>& segmentList)
{
	segmentList.clear();

	if (chunkWeight == 0)
		chunkWeight = 1;

	for (size_t l = 0; l < layerCount; l++)
	{
		const DX12_RenderLayer& layer = renderFrame.layerList[l];
		const size_t actionCount = layer.renderActionList.size();

		DX12_RecordSegment segment = {};
		segment.layerIndex = (uint16_t)l;
		segment.actionBegin = 1;

		uint32_t segmentWeight = 0;
		uint16_t depthGroup = 0;

		for (size_t i = 1; i < actionCount; i++)
		{
			const bool startsGroup = i == 1 || layer.renderActionNodeList[i].nodeDepth != layer.renderActionNodeList[i - 1].nodeDepth;
			const uint32_t weight = GetActionRecordWeight(layer, i);
			uint32_t placed = 0;

			while (weight - placed > chunkWeight - segmentWeight)
			{
				placed += chunkWeight - segmentWeight;

				segment.actionEnd = (uint16_t)(i + 1);
				segment.drawEnd = placed;
				segment.flags |= RecordSegmentFlag_SkipActionTail;
				segmentList.push_back(segment);

				segment = {};
				segment.layerIndex = (uint16_t)l;
				segment.actionBegin = (uint16_t)i;
				segment.depthGroupBegin = (uint16_t)(depthGroup + (startsGroup ? 1 : 0));
				segment.drawBegin = placed;
				segment.flags = RecordSegmentFlag_SkipActionHead;
				segmentWeight = 0;
			}

			segmentWeight += weight - placed;

			if (startsGroup)
				depthGroup++;

			if (segmentWeight >= chunkWeight && i + 1 < actionCount)
			{
				segment.actionEnd = (uint16_t)(i + 1);
				segmentList.push_back(segment);

				segment = {};
				segment.layerIndex = (uint16_t)l;
				segment.actionBegin = (uint16_t)(i + 1);
				segment.depthGroupBegin = depthGroup;
				segmentWeight = 0;
			}
		}

		segment.actionEnd = (uint16_t)(actionCount > 1 ? actionCount : 1);
		segment.flags |= RecordSegmentFlag_LayerEnd;
		segmentList.push_back(segment);
	}
}
#endif


void D3D12Renderer::RecordListBegin(ID3D12GraphicsCommandList* cmdList, DX12_RecordState& state)
{
	ID3D12DescriptorHeap* descriptorHeaps[] = { rvHeap->GetDescriptorHeap() };
	cmdList->SetDescriptorHeaps(1, descriptorHeaps);
	cmdList->SetGraphicsRootSignature(defaultRenderRootSig.Get());
	for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
		cmdList->SetGraphicsRootShaderResourceView(RootParam_ObjectSB0 + k, csBufferViewList[0].address);
	cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	const D3D12_GPU_DESCRIPTOR_HANDLE defaultSRHandle = rvHeap->GetGPUHandle(singleTextureList[0].RVHeapIndex);

	for (size_t s = 0; s < INSTANT_SLOT_MAX; s++)
	{
		state.boundSRs[s] = defaultSRHandle;
		cmdList->SetGraphicsRootDescriptorTable((UINT)(RootParam_InstantSR0 + s), defaultSRHandle);
	}

	for (size_t s = 0; s < LAYER_TEX_SLOT_MAX; s++)
		state.boundLayerTexSRs[s] = {};
	for (size_t r = 0; r < RENDER_TARGET_MAX; r++)
		state.boundRTVs[r] = {};

	state.boundDSV = {};
	state.boundRTVCount = UINT_MAX;
	state.boundViewport = {};
	state.boundScissor = {};
	state.boundTopology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
}


void D3D12Renderer::RecordSegment(ID3D12GraphicsCommandList* cmdList, DX12_RecordState& state, const DX12_RecordSegment& segment, UINT frameIdx,
	vector<D3D12_RESOURCE_BARRIER>& barrierScratch)
{
	using namespace DataHub;

	const DX12_RenderLayer& layer = renderFrames[frameIdx].layerList[segment.layerIndex];

#if RENDER_PROFILE_MODE == RENDER_PROFILE_ENABLE
	wchar_t layerMarker[16];
	swprintf_s(layerMarker, 16, L"Layer %u", (UINT)segment.layerIndex);
	PROFILE_MARK_BEGIN(cmdList, layerMarker);
#endif

	const D3D12_GPU_DESCRIPTOR_HANDLE defaultSRHandle = rvHeap->GetGPUHandle(singleTextureList[0].RVHeapIndex);

	D3D12_GPU_DESCRIPTOR_HANDLE layerTexDefaultSRs[LAYER_TEX_SLOT_MAX];
	for (size_t s = 0; s < LAYER_TEX_SLOT_MAX; s++)
		layerTexDefaultSRs[s] = rvHeap->GetGPUHandle(singleTextureList[LAYER_TEX_SLOT_INFOS[s].defaultTexId].RVHeapIndex);

	const auto& rtInstants = rtTextureInstantLists[frameIdx];
	const auto& dsInstants = dsTextureInstantLists[frameIdx];

	static const float instantClearColor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };


	cmdList->SetGraphicsRootConstantBufferView(RootParam_ConditionCB, cbArea_Condition[frameIdx]->GetGPUAddress(layer.conditionRenderData.CBAreaIndex));
	cmdList->SetGraphicsRootConstantBufferView(RootParam_LightCB, cbArea_Light[frameIdx].GetGPUAddress(layer.lightRenderData.CBAreaIndex));
	cmdList->SetGraphicsRootShaderResourceView(RootParam_ShadowPresetSB, cbArea_ShadowPreset[frameIdx].GetGPUAddress(layer.shadowPresetRenderData.CBAreaIndex));
	cmdList->SetGraphicsRoot32BitConstants(RootParam_Viewports, 4, layer.viewport, 4);

	D3D12_GPU_DESCRIPTOR_HANDLE layerTexSRs[LAYER_TEX_SLOT_MAX];
	for (size_t s = 0; s < LAYER_TEX_SLOT_MAX; s++)
	{
		layerTexSRs[s] = rvHeap->GetGPUHandle(singleTextureList[layer.layerTexIds[s]].RVHeapIndex);
		state.boundLayerTexSRs[s] = layerTexSRs[s];
		cmdList->SetGraphicsRootDescriptorTable((UINT)(RootParam_LayerTex0 + s), layerTexSRs[s]);
	}

	if (layer.layerDataTid != 0)
		cmdList->SetGraphicsRootConstantBufferView(RootParam_LayerDataCB, cbArea_DataBox[frameIdx][layer.layerDataTid].GetGPUAddress(layer.layerRenderData.CBAreaIndex));


	#pragma region Actions

	const bool skipHead = (segment.flags & RecordSegmentFlag_SkipActionHead) != 0;
	const bool skipTail = (segment.flags & RecordSegmentFlag_SkipActionTail) != 0;

	size_t depthGroup = segment.depthGroupBegin;

	for (size_t i = segment.actionBegin; i < segment.actionEnd; i++)
	{
		const DX12_RenderAction& action = layer.renderActionList[i];

		const bool actionHead = !(skipHead && i == segment.actionBegin);
		const bool actionTail = !(skipTail && i + 1 == segment.actionEnd);


		if (actionHead && (i == 1 || layer.renderActionNodeList[i].nodeDepth != layer.renderActionNodeList[i - 1].nodeDepth))
		{
			RecordActionBarriers(cmdList, layer, layer.depthBarrierLists[depthGroup], frameIdx, barrierScratch);
			depthGroup++;
		}


#if RENDER_PROFILE_MODE == RENDER_PROFILE_ENABLE
		wchar_t actionMarker[32];
		GetActionMarkerName((uint32_t)layer.renderActionNodeList[i].actionId, actionMarker, 32);
		PROFILE_MARK_BEGIN(cmdList, actionMarker);
#endif

		if (actionHead)
		{
			RecordActionBarriers(cmdList, layer, action.errorCopyBarriers, frameIdx, barrierScratch);

			for (size_t s = 0; s < INSTANT_SLOT_MAX; s++)
			{
				if (action.copySrcInstantIdx[s] == TEX_INSTANT_NONE)
					continue;

				if (s < RENDER_TARGET_MAX)
					cmdList->CopyResource(rtInstants[action.srInstantIdx[s] + layer.rtInstantOffset].Tex.Get(), rtInstants[action.copySrcInstantIdx[s] + layer.rtInstantOffset].Tex.Get());
				else
					cmdList->CopyResource(dsInstants[action.srInstantIdx[s] + layer.dsInstantOffset].Tex.Get(), dsInstants[action.copySrcInstantIdx[s] + layer.dsInstantOffset].Tex.Get());
			}

			RecordActionBarriers(cmdList, layer, action.beginBarriers, frameIdx, barrierScratch);
		}


		D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles[RENDER_TARGET_MAX];
		UINT rtvCount = 0;
		D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = {};
		const UINT clearRectCount = (action.clearMask >> CLEAR_MASK_AREA_SHIFT) & 1;
		const D3D12_RECT* clearRects = clearRectCount != 0 ? &action.scissorRect : nullptr;

		for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
		{
			const TexID texId = OutTexId(action, r);
			const bool clear = actionHead && ((action.clearMask >> r) & 1) != 0;

			if (texId == 0 && !IsOutInstant(action, r))
			{
				rtvHandles[r] = nullRTVHandle;
				continue;
			}

			if (texId != 0)
			{
				const uint16_t wIdx = texRefList_WTex[texId].idx;
				rtvHandles[r] = rtvHeap->GetCPUHandle(writableTextureList[wIdx].VHeapIndex);

				if (clear)
					cmdList->ClearRenderTargetView(rtvHandles[r], writableClearList[wIdx].Color, clearRectCount, clearRects);
			}
			else
			{
				const size_t idx = (size_t)action.slotIds[r] + layer.rtInstantOffset;
				rtvHandles[r] = rtvHeap->GetCPUHandle(rtvInstantLists[frameIdx][idx].VHeapIndex);

				if (clear)
					cmdList->ClearRenderTargetView(rtvHandles[r], instantClearColor, clearRectCount, clearRects);
			}

			rtvCount = r + 1;
		}

		const TexID dsTexId = OutTexId(action, INSTANT_SLOT_DS);
		const bool dsClear = actionHead && ((action.clearMask >> INSTANT_SLOT_DS) & 1) != 0;

		if (dsTexId != 0)
		{
			const uint16_t wIdx = texRefList_WTex[dsTexId].idx;
			const UINT dsvIndex = writableTextureList[wIdx].VHeapIndex;

			if (dsClear)
			{
				const D3D12_CLEAR_VALUE& clearValue = writableClearList[wIdx];
				cmdList->ClearDepthStencilView(dsvHeap->GetCPUHandle(dsvIndex), GetDSClearFlags(clearValue.Format), clearValue.DepthStencil.Depth, clearValue.DepthStencil.Stencil, clearRectCount, clearRects);
			}

			dsvHandle = dsvHeap->GetCPUHandle(action.dsReadOnly ? dsvIndex + 1 : dsvIndex);
		}
		else if (IsOutInstant(action, INSTANT_SLOT_DS))
		{
			const size_t idx = (size_t)action.slotIds[INSTANT_SLOT_DS] + layer.dsInstantOffset;

			if (dsClear)
				cmdList->ClearDepthStencilView(dsvHeap->GetCPUHandle(dsvInstantLists[frameIdx][idx].VHeapIndex), D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, clearRectCount, clearRects);

			dsvHandle = action.dsReadOnly
				? dsvHeap->GetCPUHandle(dsvReadOnlyInstantLists[frameIdx][idx].VHeapIndex)
				: dsvHeap->GetCPUHandle(dsvInstantLists[frameIdx][idx].VHeapIndex);
		}


		bool hasWork = action.outputSigId != OUTPUT_SIGNATURE_INVALID;
		ID3D12PipelineState* builtinPSO = nullptr;

		if (hasWork)
		{
			switch (action.actionType)
			{
			case DX12_RenderActionType_Builtin:
				if (action.builtinType == BuiltinAction_Background && layer.bgTexId != 0)
					builtinPSO = psoGeneratorList[layer.bgIsCube ? SKYBOX_PASS_PSOID : BG_PASS_PSOID].psoVariants[action.outputSigId].Get();
				hasWork = builtinPSO != nullptr;
				break;

			case DX12_RenderActionType_Edit:
				hasWork = !layer.actionRenderRequestList[i].empty() && (layer.actionRenderRequestList[i][0].renderId >> 48) != 0;
				break;

			case DX12_RenderActionType_Draw:
				hasWork = !layer.actionSortedRenderDataList[i].empty();
				break;

			default:
				hasWork = false;
				break;
			}
		}


		if (hasWork)
		{
			const OutputSignatureID sigId = action.outputSigId;


			bool rtChanged = rtvCount != state.boundRTVCount || dsvHandle.ptr != state.boundDSV.ptr;
			for (UINT r = 0; r < rtvCount && !rtChanged; r++)
				rtChanged = rtvHandles[r].ptr != state.boundRTVs[r].ptr;

			if (rtChanged)
			{
				cmdList->OMSetRenderTargets(rtvCount, rtvHandles, FALSE, dsvHandle.ptr != 0 ? &dsvHandle : nullptr);
				state.boundRTVCount = rtvCount;
				state.boundDSV = dsvHandle;
				for (UINT r = 0; r < rtvCount; r++)
					state.boundRTVs[r] = rtvHandles[r];
			}

			if (memcmp(&action.viewport, &state.boundViewport, sizeof(D3D12_VIEWPORT)) != 0)
			{
				cmdList->RSSetViewports(1, &action.viewport);
				state.boundViewport = action.viewport;
			}
			if (memcmp(&action.scissorRect, &state.boundScissor, sizeof(D3D12_RECT)) != 0)
			{
				cmdList->RSSetScissorRects(1, &action.scissorRect);
				state.boundScissor = action.scissorRect;
			}
			cmdList->SetGraphicsRoot32BitConstants(RootParam_Viewports, 4, &action.viewport, 0);

			for (size_t s = 0; s < INSTANT_SLOT_MAX; s++)
			{
				D3D12_GPU_DESCRIPTOR_HANDLE handle = defaultSRHandle;

				if (action.srInstantIdx[s] != TEX_INSTANT_NONE)
				{
					if (s < RENDER_TARGET_MAX)
						handle = rvHeap->GetGPUHandle(rtSTexInstantLists[frameIdx][(size_t)action.srInstantIdx[s] + layer.rtInstantOffset].RVHeapIndex);
					else
						handle = rvHeap->GetGPUHandle(dsSTexInstantLists[frameIdx][(size_t)action.srInstantIdx[s] + layer.dsInstantOffset].RVHeapIndex);
				}

				if (handle.ptr != state.boundSRs[s].ptr)
				{
					cmdList->SetGraphicsRootDescriptorTable((UINT)(RootParam_InstantSR0 + s), handle);
					state.boundSRs[s] = handle;
				}
			}

			for (size_t s = 0; s < LAYER_TEX_SLOT_MAX; s++)
			{
				const D3D12_GPU_DESCRIPTOR_HANDLE handle = ((action.layerTexHideMask >> s) & 1) != 0 ? layerTexDefaultSRs[s] : layerTexSRs[s];

				if (handle.ptr != state.boundLayerTexSRs[s].ptr)
				{
					cmdList->SetGraphicsRootDescriptorTable((UINT)(RootParam_LayerTex0 + s), handle);
					state.boundLayerTexSRs[s] = handle;
				}
			}

			if (action.actionDataTid != 0)
				cmdList->SetGraphicsRootConstantBufferView(RootParam_ActionCB, cbArea_DataBox[frameIdx][action.actionDataTid].GetGPUAddress(action.actionRenderData.CBAreaIndex));


			switch (action.actionType)
			{
			case DX12_RenderActionType_Builtin:
			{
				if (state.boundTopology != D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST)
				{
					cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
					state.boundTopology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
				}
				cmdList->SetPipelineState(builtinPSO);

				cmdList->SetGraphicsRootDescriptorTable(RootParam_CTexTable, rvHeap->GetGPUHandle(singleTextureList[layer.bgTexId].RVHeapIndex));
				cmdList->SetGraphicsRoot32BitConstants(RootParam_Constants, 4, layer.bgColor, 0);
				cmdList->DrawInstanced(3, 1, 0, 0);
				break;
			}

			case DX12_RenderActionType_Edit:
			{
				const RenderID renderId = layer.actionRenderRequestList[i][0].renderId;
				const PSOID psoId = (PSOID)(renderId >> 48);
				const CTexID cTexId = (CTexID)((renderId >> 32) & 0xFFFF);

				if (state.boundTopology != D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST)
				{
					cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
					state.boundTopology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
				}
				cmdList->SetPipelineState(psoGeneratorList[psoId].psoVariants[sigId].Get());
				cmdList->SetGraphicsRootDescriptorTable(RootParam_CTexTable, rvHeap->GetGPUHandle(combinedTextureList[cTexId].RVHeapIndex));

				const DX12_RenderDrawData& extData = layer.actionSortedRenderDataList[i][0];
				for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
				{
					const DataBoxTID tid = action.dataTids[k];
					const uint32_t idx = extData.datas[k].CBAreaIndex;

					if (tid == 0)
						continue;

					if (tid == DataBoxType_CSBuffer)
						cmdList->SetGraphicsRootShaderResourceView(RootParam_ObjectSB0 + k, csBufferViewList[idx].address);
					else if (dataStructuredList[tid])
						cmdList->SetGraphicsRootShaderResourceView(RootParam_ObjectSB0 + k, cbArea_DataBox[frameIdx][tid].GetGPUAddress(idx));
					else
						cmdList->SetGraphicsRootConstantBufferView(RootParam_ObjectCB0 + k, cbArea_DataBox[frameIdx][tid].GetGPUAddress(idx));
				}

				cmdList->DrawInstanced(3, 1, 0, 0);
				break;
			}

			case DX12_RenderActionType_Draw:
			{
				const auto& sortedList = layer.actionSortedRenderDataList[i];

				RenderIdProvider* provider = GetRenderIdProvider(action.renderIdType);

				RenderId_ParseFlag psoFlag, cTexFlag, sTexFlag, instFlag;
				const uint64_t PSOMASK = provider->GetDrawPropIdMask(psoFlag);
				const uint64_t CTEXMASK = provider->GetTexPropIdMask(cTexFlag);
				const uint64_t STEXMASK = provider->GetTexIdMask(sTexFlag);
				const uint64_t INSTMASK = provider->GetInstanceCountMask(instFlag);
				
				const int PSOSHIFT = PSOMASK ? countr_zero(PSOMASK) : 0;
				const int CTEXSHIFT = CTEXMASK ? countr_zero(CTEXMASK) : 0;
				const int STEXSHIFT = STEXMASK ? countr_zero(STEXMASK) : 0;
				const int INSTSHIFT = INSTMASK ? countr_zero(INSTMASK) : 0;
				
				const bool useCTex = (cTexFlag == RenderId_ParseFlag_OK) && CTEXMASK != 0;
				const bool useSTex = (sTexFlag == RenderId_ParseFlag_OK) && STEXMASK != 0;
				const bool useInstBit = (instFlag == RenderId_ParseFlag_OK) && INSTMASK != 0;
				const bool useInstSlot = (instFlag == RenderId_ParseFlag_OnHanded);

				UINT slotCount = 0;
				UINT slotK[DRAWREQ_DATABOX_MAX];
				D3D12_GPU_VIRTUAL_ADDRESS slotBase[DRAWREQ_DATABOX_MAX];
				UINT slotStride[DRAWREQ_DATABOX_MAX];
				UINT sbCount = 0;
				UINT sbK[DRAWREQ_DATABOX_MAX];
				D3D12_GPU_VIRTUAL_ADDRESS sbBase[DRAWREQ_DATABOX_MAX];
				UINT sbStride[DRAWREQ_DATABOX_MAX];

				for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
				{
					const DataBoxTID tid = action.dataTids[k];
					if (tid == 0)
						continue;

					if (tid == DataBoxType_CSBuffer)
					{
						sbK[sbCount] = k;
						sbBase[sbCount] = 0;
						sbStride[sbCount] = 0;
						sbCount++;
						continue;
					}

					if (dataStructuredList[tid])
					{
						sbK[sbCount] = k;
						sbBase[sbCount] = cbArea_DataBox[frameIdx][tid].GetGPUAddress(0);
						sbStride[sbCount] = cbArea_DataBox[frameIdx][tid].GetStride();
						sbCount++;
						continue;
					}

					slotK[slotCount] = k;
					slotBase[slotCount] = cbArea_DataBox[frameIdx][tid].GetGPUAddress(0);
					slotStride[slotCount] = cbArea_DataBox[frameIdx][tid].GetStride();
					slotCount++;
				}

				PSOID prevPsoId = 0;
				CTexID prevCTexId = 0xFFFF;
				STexID prevSTexId = 0xFFFF;
				MeshID prevMeshId = 0xFFFF;
				uint32_t prevSlotIdx[DRAWREQ_DATABOX_MAX];
				for (UINT a = 0; a < DRAWREQ_DATABOX_MAX; a++)
					prevSlotIdx[a] = UINT32_MAX;
				uint32_t prevSBId[DRAWREQ_DATABOX_MAX];
				for (UINT a = 0; a < DRAWREQ_DATABOX_MAX; a++)
					prevSBId[a] = UINT32_MAX;

				const size_t drawBegin = actionHead ? 0 : segment.drawBegin;
				const size_t drawEnd = actionTail ? sortedList.size() : segment.drawEnd;

				for (size_t j = drawBegin; j < drawEnd; j++)
				{
					const DX12_RenderDrawData& draw = sortedList[j];

					const PSOID psoId = (PSOID)((draw.renderId & PSOMASK) >> PSOSHIFT);
					if (psoId != prevPsoId)
					{
						if (psoId != 0)
						{
							cmdList->SetPipelineState(psoGeneratorList[psoId].psoVariants[sigId].Get());

							const D3D_PRIMITIVE_TOPOLOGY topology = ToTopology(psoGeneratorList[psoId].psoBody.topology);
							if (topology != state.boundTopology)
							{
								cmdList->IASetPrimitiveTopology(topology);
								state.boundTopology = topology;
							}
						}
						prevPsoId = psoId;
					}
					if (psoId == 0)
						continue;

					if (useCTex)
					{
						const CTexID cTexId = (CTexID)((draw.renderId & CTEXMASK) >> CTEXSHIFT);
						if (cTexId != prevCTexId)
						{
							cmdList->SetGraphicsRootDescriptorTable(RootParam_CTexTable, rvHeap->GetGPUHandle(combinedTextureList[cTexId].RVHeapIndex));
							prevCTexId = cTexId;
						}
					}
					if (useSTex)
					{
						const STexID sTexId = (STexID)((draw.renderId & STEXMASK) >> STEXSHIFT);
						if (sTexId != prevSTexId)
						{
							cmdList->SetGraphicsRootDescriptorTable(RootParam_CTexTable, rvHeap->GetGPUHandle(singleTextureList[sTexId].RVHeapIndex));
							prevSTexId = sTexId;
						}
					}

					const DX12_MeshView& meshView = meshViewList[draw.meshId];
					if (draw.meshId != prevMeshId)
					{
						cmdList->IASetVertexBuffers(0, 1, &meshView.VBV);
						cmdList->IASetIndexBuffer(&meshView.IBV);
						prevMeshId = draw.meshId;
					}

					for (UINT a = 0; a < slotCount; a++)
					{
						const uint32_t idx = draw.datas[slotK[a]].CBAreaIndex;
						if (idx == prevSlotIdx[a])
							continue;

						cmdList->SetGraphicsRootConstantBufferView(RootParam_ObjectCB0 + slotK[a], slotBase[a] + (UINT64)idx * slotStride[a]);
						prevSlotIdx[a] = idx;
					}

					for (UINT a = 0; a < sbCount; a++)
					{
						const uint32_t sbId = draw.datas[sbK[a]].CBAreaIndex;
						if (sbId == prevSBId[a])
							continue;

						if (sbStride[a] != 0)
							cmdList->SetGraphicsRootShaderResourceView(RootParam_ObjectSB0 + sbK[a], sbBase[a] + (UINT64)sbId * sbStride[a]);
						else
							cmdList->SetGraphicsRootShaderResourceView(RootParam_ObjectSB0 + sbK[a], csBufferViewList[sbId].address);
						prevSBId[a] = sbId;
					}

					UINT instanceCount = 1;

					if (useInstBit)
						instanceCount = (UINT)((draw.renderId & INSTMASK) >> INSTSHIFT);
					else if (useInstSlot)
						instanceCount = draw.datas[INSTMASK].CBAreaIndex;

					if (instanceCount == 0)
						instanceCount = 1;

					const DX12_SubMesh& sub = meshView.subMeshes[draw.subMeshId];
					
					cmdList->DrawIndexedInstanced(sub.indexCount, instanceCount, sub.indexStart, sub.baseVertex, 0);
				}
				break;
			}

			default:
				break;
			}
		}


		if (action.actionType == DX12_RenderActionType_Compute)
			RecordComputeAction(cmdList, layer, i, frameIdx, defaultSRHandle);


		if (actionTail)
			RecordActionBarriers(cmdList, layer, action.endBarriers, frameIdx, barrierScratch);
		PROFILE_MARK_END(cmdList);
	}

	#pragma endregion


	if ((segment.flags & RecordSegmentFlag_LayerEnd) != 0)
	{
		RecordActionBarriers(cmdList, layer, layer.finalBarriers, frameIdx, barrierScratch);

		if (layer.compositeTexId != 0 && layer.compositeTexId != LAYER_COMPOSITE_NONE)
		{
			const D3D12_GPU_DESCRIPTOR_HANDLE targetSrcHandle = GetLayerResultHandle(layer, frameIdx);

			ID3D12Resource* targetTex = textureList[layer.compositeTexId].Tex.Get();
			const D3D12_RESOURCE_DESC targetDesc = targetTex->GetDesc();
			const D3D12_CPU_DESCRIPTOR_HANDLE targetRTV = rtvHeap->GetCPUHandle(writableTextureList[texRefList_WTex[layer.compositeTexId].idx].VHeapIndex);
			const D3D12_VIEWPORT targetViewport = { 0.0f, 0.0f, (float)targetDesc.Width, (float)targetDesc.Height, 0.0f, 1.0f };
			const D3D12_RECT targetScissor = { 0, 0, (LONG)targetDesc.Width, (LONG)targetDesc.Height };

			auto targetBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(targetTex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
			cmdList->ResourceBarrier(1, &targetBeginBar);

			cmdList->OMSetRenderTargets(1, &targetRTV, FALSE, nullptr);
			cmdList->RSSetViewports(1, &targetViewport);
			cmdList->RSSetScissorRects(1, &targetScissor);

			if (state.boundTopology != D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST)
			{
				cmdList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
				state.boundTopology = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
			}
			cmdList->SetPipelineState(compositePSO.Get());

			if (targetSrcHandle.ptr != state.boundSRs[0].ptr)
			{
				cmdList->SetGraphicsRootDescriptorTable(RootParam_InstantSR0, targetSrcHandle);
				state.boundSRs[0] = targetSrcHandle;
			}

			const float targetConstants[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
			cmdList->SetGraphicsRoot32BitConstants(RootParam_Constants, 4, targetConstants, 0);

			cmdList->DrawInstanced(3, 1, 0, 0);

			auto targetEndBar = CD3DX12_RESOURCE_BARRIER::Transition(targetTex, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
			cmdList->ResourceBarrier(1, &targetEndBar);

			state.boundRTVCount = UINT_MAX;
			state.boundViewport = targetViewport;
			state.boundScissor = targetScissor;
		}
	}

	PROFILE_MARK_END(cmdList);
}


D3D12_GPU_DESCRIPTOR_HANDLE D3D12Renderer::GetLayerResultHandle(const DX12_RenderLayer& layer, UINT frameIdx)
{
	for (size_t i = layer.renderActionList.size(); i > 1; i--)
	{
		const DX12_RenderAction& action = layer.renderActionList[i - 1];

		if (action.outputSigId == OUTPUT_SIGNATURE_INVALID || action.actionType == DX12_RenderActionType_Compute)
			continue;
		if (!IsOutInstant(action, 0))
			continue;

		return rvHeap->GetGPUHandle(rtSTexInstantLists[frameIdx][(size_t)action.slotIds[0] + layer.rtInstantOffset].RVHeapIndex);
	}

	return rvHeap->GetGPUHandle(singleTextureList[DEFAULT_TEX_TRANSPARENT].RVHeapIndex);
}


void D3D12Renderer::RecordActionBarriers(ID3D12GraphicsCommandList* cmdList, const DX12_RenderLayer& layer,
	const vector<DX12_ActionBarrier>& barriers, UINT frameIdx, vector<D3D12_RESOURCE_BARRIER>& barrierScratch)
{
	if (barriers.empty())
		return;

	const auto& rtInstants = rtTextureInstantLists[frameIdx];
	const auto& dsInstants = dsTextureInstantLists[frameIdx];

	barrierScratch.clear();

	for (const DX12_ActionBarrier& barrier : barriers)
	{
		ID3D12Resource* res;

		switch (barrier.target)
		{
		case DX12_BarrierTarget_Loaded:		res = textureList[barrier.id].Tex.Get();							break;
		case DX12_BarrierTarget_RTInstant:	res = rtInstants[barrier.id + layer.rtInstantOffset].Tex.Get();	break;
		case DX12_BarrierTarget_Buffer:		res = csBufferList[barrier.id].Res.Get();							break;
		default:							res = dsInstants[barrier.id + layer.dsInstantOffset].Tex.Get();	break;
		}

		barrierScratch.push_back(CD3DX12_RESOURCE_BARRIER::Transition(res, barrier.before, barrier.after));
	}

	cmdList->ResourceBarrier((UINT)barrierScratch.size(), barrierScratch.data());
}


void D3D12Renderer::RecordComputeAction(ID3D12GraphicsCommandList* cmdList, const DX12_RenderLayer& layer, size_t actionIdx, UINT frameIdx, D3D12_GPU_DESCRIPTOR_HANDLE defaultSRHandle)
{
	const DX12_RenderAction& action = layer.renderActionList[actionIdx];
	const auto& requestList = layer.actionRenderRequestList[actionIdx];

	if (requestList.empty())
		return;

	const RenderID packed = requestList[0].renderId;
	const ShaderID csId = (ShaderID)(packed >> 48);
	const UINT dispatchX = (UINT)((packed >> 32) & 0xFFFF);
	const UINT dispatchY = (UINT)((packed >> 16) & 0xFFFF);
	const UINT dispatchZ = (UINT)(packed & 0xFFFF);

	if (csId == 0)
		return;


	cmdList->SetComputeRootSignature(computeRootSig.Get());
	cmdList->SetPipelineState(computePSOList[csId].pso.Get());


	cmdList->SetComputeRootConstantBufferView(RootParamCS_ConditionCB, cbArea_Condition[frameIdx]->GetGPUAddress(layer.conditionRenderData.CBAreaIndex));
	cmdList->SetComputeRootConstantBufferView(RootParamCS_LightCB, cbArea_Light[frameIdx].GetGPUAddress(layer.lightRenderData.CBAreaIndex));
	cmdList->SetComputeRootShaderResourceView(RootParamCS_ShadowPresetSB, cbArea_ShadowPreset[frameIdx].GetGPUAddress(layer.shadowPresetRenderData.CBAreaIndex));

	if (layer.layerDataTid != 0)
		cmdList->SetComputeRootConstantBufferView(RootParamCS_LayerDataCB, cbArea_DataBox[frameIdx][layer.layerDataTid].GetGPUAddress(layer.layerRenderData.CBAreaIndex));

	if (action.actionDataTid != 0 && dataStructuredList[action.actionDataTid])
		cmdList->SetComputeRootShaderResourceView(RootParamCS_ActionSB, cbArea_DataBox[frameIdx][action.actionDataTid].GetGPUAddress(action.actionRenderData.CBAreaIndex));
	else
	{
		cmdList->SetComputeRootShaderResourceView(RootParamCS_ActionSB, csBufferViewList[0].address);

		if (action.actionDataTid != 0)
			cmdList->SetComputeRootConstantBufferView(RootParamCS_ActionCB, cbArea_DataBox[frameIdx][action.actionDataTid].GetGPUAddress(action.actionRenderData.CBAreaIndex));
	}

	const DX12_RenderDrawData& extData = layer.actionSortedRenderDataList[actionIdx][0];
	for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
	{
		const DataHub::DataBoxTID tid = action.dataTids[k];
		if (tid == 0)
			continue;

		cmdList->SetComputeRootConstantBufferView(RootParamCS_ExtCB0 + k, cbArea_DataBox[frameIdx][tid].GetGPUAddress(extData.datas[k].CBAreaIndex));
	}


	for (size_t s = 0; s < INSTANT_SLOT_MAX; s++)
	{
		D3D12_GPU_DESCRIPTOR_HANDLE handle = defaultSRHandle;

		if (action.srInstantIdx[s] != TEX_INSTANT_NONE)
		{
			if (s < RENDER_TARGET_MAX)
				handle = rvHeap->GetGPUHandle(rtSTexInstantLists[frameIdx][(size_t)action.srInstantIdx[s] + layer.rtInstantOffset].RVHeapIndex);
			else
				handle = rvHeap->GetGPUHandle(dsSTexInstantLists[frameIdx][(size_t)action.srInstantIdx[s] + layer.dsInstantOffset].RVHeapIndex);
		}

		cmdList->SetComputeRootDescriptorTable((UINT)(RootParamCS_InstantSR0 + s), handle);
	}


	const D3D12_GPU_VIRTUAL_ADDRESS dummyAddress = csBufferViewList[0].address;

	for (UINT k = 0; k < COMPUTE_BINDING_MAX; k++)
	{
		const size_t readSlot = CS_SLOT_READ0 + k;
		const uint16_t readId = action.slotIds[readSlot];

		if (IsCSTexture(action, readSlot))
		{
			cmdList->SetComputeRootShaderResourceView(RootParamCS_ReadBuffer0 + k, dummyAddress);
			cmdList->SetComputeRootDescriptorTable(RootParamCS_ReadTex0 + k, rvHeap->GetGPUHandle(singleTextureList[readId].RVHeapIndex));
		}
		else
		{
			cmdList->SetComputeRootShaderResourceView(RootParamCS_ReadBuffer0 + k, csBufferViewList[readId].address);
			cmdList->SetComputeRootDescriptorTable(RootParamCS_ReadTex0 + k, defaultSRHandle);
		}

		const size_t writeSlot = CS_SLOT_WRITE0 + k;
		const uint16_t writeId = action.slotIds[writeSlot];

		if (writeId == 0)
			continue;

		if (IsCSTexture(action, writeSlot))
			cmdList->SetComputeRootDescriptorTable(RootParamCS_WriteTex0 + k, rvHeap->GetGPUHandle(writableTextureList[texRefList_WTex[writeId].idx].VHeapIndex));
		else
			cmdList->SetComputeRootUnorderedAccessView(RootParamCS_WriteBuffer0 + k, csBufferViewList[writeId].address);
	}


	cmdList->Dispatch(dispatchX, dispatchY, dispatchZ);
}


void D3D12Renderer::CopyDynamicData(UINT frameIdx)
{
	using namespace DataHub;

	for (const auto& pending : pendingDynamicMeshList)
	{
		const MeshID id = pending.first;
		const Mesh& src = pending.second;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[meshRefList_Dynamic[id]];
		const DX12_MeshView& view = meshViewList[id];

		const void* vertexData = nullptr;

		switch (src.vertexType)
		{
		case VertexType_Simple:	vertexData = src.verticesSimple.data();	break;
		case VertexType_Static:	vertexData = src.verticesStatic.data();	break;
		case VertexType_Skinned:	vertexData = src.verticesSkinned.data();	break;
		}

		BYTE* dstData = dynamic.mapped + dynamic.slotSize * frameIdx;
		memcpy(dstData, vertexData, view.VBV.SizeInBytes);

		if (!src.indices.empty())
			memcpy(dstData + view.VBV.SizeInBytes, src.indices.data(), view.IBV.SizeInBytes);
	}

	for (const auto& pending : pendingDynamicTextureList)
	{
		const TexID id = pending.first;
		const Texture& src = pending.second;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[texRefList_Dynamic[id]];

		const D3D12_RESOURCE_DESC desc = textureList[id].Tex->GetDesc();

		UINT64 offset = dynamic.slotSize * frameIdx;

		for (UINT s = 0; s < dynamic.subCount; s++)
		{
			D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
			UINT rowCount = 0;
			UINT64 rowSize = 0;
			offset = PlaceDynamicSubresource(desc, s, offset, footprint, rowCount, rowSize);

			const SubresourceData& sub = src.subresources[s];
			BYTE* dstData = dynamic.mapped + footprint.Offset;
			const std::byte* srcData = src.rawData.data() + sub.offset;

			for (UINT r = 0; r < rowCount * footprint.Footprint.Depth; r++)
				memcpy(dstData + (size_t)footprint.Footprint.RowPitch * r, srcData + (size_t)sub.slicePitch * (r / rowCount) + (size_t)sub.rowPitch * (r % rowCount), (size_t)rowSize);
		}
	}

	for (const auto& pending : pendingDynamicCSBufferList)
	{
		const CSBufferID id = pending.first;
		const ComputeBuffer& src = pending.second;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[csBufferRefList_Dynamic[id]];

		memcpy(dynamic.mapped + dynamic.slotSize * frameIdx, src.data.data(), src.data.size());
	}
}

void D3D12Renderer::RecordDynamicCopies(ID3D12GraphicsCommandList* cmdList, UINT frameIdx)
{
	for (const auto& home : asyncHomeBarrierList)
	{
		auto homeBar = CD3DX12_RESOURCE_BARRIER::Transition(home.first.Get(), D3D12_RESOURCE_STATE_COMMON, home.second);
		cmdList->ResourceBarrier(1, &homeBar);
	}

	for (const auto& pending : pendingDynamicMeshList)
	{
		const MeshID id = pending.first;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[meshRefList_Dynamic[id]];
		const DX12_MeshView& view = meshViewList[id];
		ID3D12Resource* dstVB = meshList[id].VB.Get();
		ID3D12Resource* dstIB = meshList[id].IB.Get();

		const UINT64 offset = dynamic.slotSize * frameIdx;

		auto vbBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(dstVB, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST);
		cmdList->ResourceBarrier(1, &vbBeginBar);

		cmdList->CopyBufferRegion(dstVB, 0, dynamic.Upload.Get(), offset, view.VBV.SizeInBytes);

		auto vbEndBar = CD3DX12_RESOURCE_BARRIER::Transition(dstVB, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
		cmdList->ResourceBarrier(1, &vbEndBar);

		if (pending.second.indices.empty())
			continue;

		auto ibBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(dstIB, D3D12_RESOURCE_STATE_INDEX_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST);
		cmdList->ResourceBarrier(1, &ibBeginBar);

		cmdList->CopyBufferRegion(dstIB, 0, dynamic.Upload.Get(), offset + view.VBV.SizeInBytes, view.IBV.SizeInBytes);

		auto ibEndBar = CD3DX12_RESOURCE_BARRIER::Transition(dstIB, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER);
		cmdList->ResourceBarrier(1, &ibEndBar);
	}

	for (const auto& pending : pendingDynamicTextureList)
	{
		const TexID id = pending.first;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[texRefList_Dynamic[id]];
		ID3D12Resource* dstTex = textureList[id].Tex.Get();

		const D3D12_RESOURCE_DESC desc = dstTex->GetDesc();

		auto dynamicBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(dstTex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
		cmdList->ResourceBarrier(1, &dynamicBeginBar);

		UINT64 offset = dynamic.slotSize * frameIdx;

		for (UINT s = 0; s < dynamic.subCount; s++)
		{
			D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
			UINT rowCount = 0;
			UINT64 rowSize = 0;
			offset = PlaceDynamicSubresource(desc, s, offset, footprint, rowCount, rowSize);

			const CD3DX12_TEXTURE_COPY_LOCATION copyDst(dstTex, s);
			const CD3DX12_TEXTURE_COPY_LOCATION copySrc(dynamic.Upload.Get(), footprint);
			cmdList->CopyTextureRegion(&copyDst, 0, 0, 0, &copySrc, nullptr);
		}

		auto dynamicEndBar = CD3DX12_RESOURCE_BARRIER::Transition(dstTex, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
		cmdList->ResourceBarrier(1, &dynamicEndBar);
	}

	for (const auto& pending : pendingDynamicCSBufferList)
	{
		const CSBufferID id = pending.first;
		const DX12_DynamicUpload& dynamic = dynamicUploadList[csBufferRefList_Dynamic[id]];
		const DX12_Buffer& buffer = csBufferList[id];
		ID3D12Resource* dstBuffer = buffer.Res.Get();

		auto bufferBeginBar = CD3DX12_RESOURCE_BARRIER::Transition(dstBuffer, CSBUFFER_HOME_STATE, D3D12_RESOURCE_STATE_COPY_DEST);
		cmdList->ResourceBarrier(1, &bufferBeginBar);

		cmdList->CopyBufferRegion(dstBuffer, 0, dynamic.Upload.Get(), dynamic.slotSize * frameIdx, (UINT64)buffer.stride * buffer.count);

		auto bufferEndBar = CD3DX12_RESOURCE_BARRIER::Transition(dstBuffer, D3D12_RESOURCE_STATE_COPY_DEST, CSBUFFER_HOME_STATE);
		cmdList->ResourceBarrier(1, &bufferEndBar);
	}
}

#pragma endregion

}