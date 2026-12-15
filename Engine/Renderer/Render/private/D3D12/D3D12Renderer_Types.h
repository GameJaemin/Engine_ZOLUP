#pragma once

#include "D3D12Includes.h"
#include "RenderOption.h"
#include "DataHub.h"

#include <memory>
#include <cwchar>


namespace Hakko
{

using Microsoft::WRL::ComPtr;
using namespace DirectX;

#pragma region Typedefs

typedef DataHub::MeshID MeshID;

typedef DataHub::SubMeshID SubMeshID;


typedef DataHub::TexID TexID, STexID;


typedef DataHub::TexPropID CTexID;


typedef DataHub::ShaderID ShaderID;

typedef DataHub::CSBufferID CSBufferID;

typedef DataHub::DrawProp PSOBody;

typedef DataHub::DrawPropID PSOID;

typedef uint8_t OutputSignatureID;


typedef DataHub::RenderID RenderID;

typedef DataHub::ActionID ActionID;


constexpr uint16_t DEFAULT_RES_MESH_COUNT = RESERVED_MESH_COUNT;
constexpr uint16_t DEFAULT_RES_TEX_COUNT = RESERVED_TEXTURE_COUNT;
constexpr uint16_t DEFAULT_RES_CSBUFFER_COUNT = RESERVED_CSBUFFER_COUNT;
constexpr uint32_t DEFAULT_RES_SHADER_COUNT = RESERVED_SHADER_COUNT;
constexpr uint16_t DEFAULT_RES_PSOBODY_COUNT = RESERVED_DRAWPROP_COUNT;
constexpr uint16_t DEFAULT_RES_CTEX_COUNT = RESERVED_TEXPROP_COUNT;

constexpr uint32_t DEFAULT_SHADER_COMPOSITE_PS = 1;
constexpr uint32_t DEFAULT_SHADER_SKYBOX_VS = 2;
constexpr uint32_t DEFAULT_SHADER_SKYBOX_PS = 3;
constexpr uint32_t DEFAULT_SHADER_BG_PS = 4;
constexpr uint32_t DEFAULT_SHADER_WORLD_VS = RESERVED_SHADER_WORLD_VS_ID;
constexpr uint32_t DEFAULT_SHADER_WORLD_OPQ_PS = RESERVED_SHADER_WORLD_OPQ_PS_ID;
constexpr uint32_t DEFAULT_SHADER_WORLD_TP_PS = RESERVED_SHADER_WORLD_TP_PS_ID;
constexpr uint32_t DEFAULT_SHADER_PARTICLE_VS = RESERVED_SHADER_PARTICLE_VS_ID;
constexpr uint32_t DEFAULT_SHADER_PARTICLE_PS = RESERVED_SHADER_PARTICLE_PS_ID;
constexpr uint32_t DEFAULT_SHADER_PARTICLE_DUST_PS = RESERVED_SHADER_PARTICLE_DUST_PS_ID;
constexpr uint32_t DEFAULT_SHADER_SHADOW_VS = RESERVED_SHADER_SHADOW_VS_ID;
constexpr uint32_t DEFAULT_SHADER_PP_VS = RESERVED_SHADER_PP_VS_ID;
constexpr uint32_t DEFAULT_SHADER_SSAO_PS = RESERVED_SHADER_SSAO_PS_ID;
constexpr uint32_t DEFAULT_SHADER_AOBLUR_PS = RESERVED_SHADER_AOBLUR_PS_ID;
constexpr uint32_t DEFAULT_SHADER_DEFERRED_LIGHTING_PS = RESERVED_SHADER_DEFERRED_LIGHTING_PS_ID;
constexpr uint32_t DEFAULT_SHADER_BLOOM_PREFILTER_PS = RESERVED_SHADER_BLOOM_PREFILTER_PS_ID;
constexpr uint32_t DEFAULT_SHADER_BLOOM_DOWN_PS = RESERVED_SHADER_BLOOM_DOWN_PS_ID;
constexpr uint32_t DEFAULT_SHADER_BLOOM_UP_PS = RESERVED_SHADER_BLOOM_UP_PS_ID;
constexpr uint32_t DEFAULT_SHADER_BLOOM_COMBINE_PS = RESERVED_SHADER_BLOOM_COMBINE_PS_ID;
constexpr uint32_t DEFAULT_SHADER_TONEMAP_PS = RESERVED_SHADER_TONEMAP_PS_ID;
constexpr uint32_t DEFAULT_SHADER_FXAA_PS = RESERVED_SHADER_FXAA_PS_ID;
constexpr uint32_t DEFAULT_SHADER_SKINNING_CS = RESERVED_SHADER_SKINNING_CS_ID;
constexpr uint32_t DEFAULT_SHADER_PARTICLE_CS = RESERVED_SHADER_PARTICLE_CS_ID;
constexpr uint32_t DEFAULT_SHADER_PARTICLE_BURST_CS = RESERVED_SHADER_PARTICLE_BURST_CS_ID;
constexpr uint32_t DEFAULT_SHADER_PICK_PS = RESERVED_SHADER_PICK_PS_ID;
constexpr uint32_t DEFAULT_SHADER_DEBUG_PS = RESERVED_SHADER_DEBUG_PS_ID;
constexpr uint32_t DEFAULT_SHADER_DEBUG_HIGHLIGHT_PS = RESERVED_SHADER_DEBUG_HIGHLIGHT_PS_ID;
constexpr uint32_t DEFAULT_SHADER_FOG_PS = RESERVED_SHADER_FOG_PS_ID;
constexpr uint32_t DEFAULT_SHADER_FOG_LIGHT_CS = RESERVED_SHADER_FOG_LIGHT_CS_ID;
constexpr uint32_t DEFAULT_SHADER_FOG_INTEGRATE_CS = RESERVED_SHADER_FOG_INTEGRATE_CS_ID;
constexpr uint32_t DEFAULT_SHADER_SCREEN_QUAD_VS = RESERVED_SHADER_SCREEN_QUAD_VS_ID;
constexpr uint32_t DEFAULT_SHADER_SCREEN_PS = RESERVED_SHADER_SCREEN_PS_ID;
constexpr uint32_t DEFAULT_SHADER_SCREEN_MESH_VS = RESERVED_SHADER_SCREEN_MESH_VS_ID;
constexpr uint32_t DEFAULT_SHADER_SCREEN_INSTANCED_VS = RESERVED_SHADER_SCREEN_INSTANCED_VS_ID;
constexpr uint32_t DEFAULT_SHADER_FINISH_PS = RESERVED_SHADER_FINISH_PS_ID;
constexpr uint32_t DEFAULT_SHADER_LENS_PS = RESERVED_SHADER_LENS_PS_ID;
constexpr uint32_t DEFAULT_SHADER_DOF_PS = RESERVED_SHADER_DOF_PS_ID;
constexpr uint32_t DEFAULT_SHADER_GODRAY_PS = RESERVED_SHADER_GODRAY_PS_ID;
constexpr uint32_t DEFAULT_SHADER_FXAA_QUALITY_PS = RESERVED_SHADER_FXAA_QUALITY_PS_ID;
constexpr uint32_t DEFAULT_SHADER_SHARPEN_PS = RESERVED_SHADER_SHARPEN_PS_ID;
constexpr uint32_t DEFAULT_SHADER_RADIAL_BLUR_PS = RESERVED_SHADER_RADIAL_BLUR_PS_ID;
constexpr uint32_t DEFAULT_SHADER_GLITCH_PS = RESERVED_SHADER_GLITCH_PS_ID;
static_assert(DEFAULT_SHADER_BG_PS + 1 == DEFAULT_SHADER_WORLD_VS, "렌더러 내부 셰이더 칸과 허브 기본 제공 셰이더 칸이 안 이어짐");
static_assert(DEFAULT_SHADER_SCREEN_INSTANCED_VS + 1 == DEFAULT_RES_SHADER_COUNT, "빌트인 셰이더 수가 허브 예약 (RESERVED_SHADER_COUNT) 과 다름");

constexpr uint16_t DEFAULT_MESH_WIREBOX = RESERVED_MESH_WIREBOX_ID;
static_assert(DEFAULT_MESH_WIREBOX + 1 == DEFAULT_RES_MESH_COUNT, "빌트인 메쉬 수가 허브 예약 (RESERVED_MESH_COUNT) 과 다름");

constexpr uint16_t DEFAULT_TEX_TRANSPARENT = RESERVED_TEX_TRANSPARENT_ID;
constexpr uint16_t DEFAULT_TEX_NONE_SHADOW = RESERVED_TEX_NONE_SHADOW_ID;
constexpr uint16_t DEFAULT_TEX_NONE_CUBE = RESERVED_TEX_NONE_CUBE_ID;
constexpr uint16_t DEFAULT_TEX_BRDF_LUT = RESERVED_TEX_BRDF_LUT_ID;
constexpr uint16_t DEFAULT_TEX_NONE_VOLUME = RESERVED_TEX_NONE_VOLUME_ID;
static_assert(DEFAULT_TEX_NONE_VOLUME + 1 == DEFAULT_RES_TEX_COUNT, "빌트인 텍스처 수가 허브 예약 (RESERVED_TEXTURE_COUNT) 과 다름");

constexpr size_t READBACK_REQUEST_MAX = RENDER_READBACK_MAX;


#pragma region RenderResource

#pragma region Vertex

struct DX12_Mesh{
	ComPtr<ID3D12Resource> VB;
	ComPtr<ID3D12Resource> IB;

	DataHub::VertexType vertexType = DataHub::VertexType_Simple;
	UINT vertexCount = 0;
	UINT indexCount = 0;
};

struct DX12_SubMesh{
	UINT indexStart;
	UINT indexCount;
	INT baseVertex;
};

#pragma endregion


#pragma region Buffer

constexpr D3D12_RESOURCE_STATES CSBUFFER_HOME_STATE =
	D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE |
	D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
	D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;

constexpr UINT CSBUFFER_DUMMY_STRIDE = 4;
constexpr UINT CSBUFFER_DUMMY_COUNT = 64;

struct DX12_Buffer{
	ComPtr<ID3D12Resource> Res;
	UINT stride = 0;
	UINT count = 0;
};

#pragma endregion


#pragma region Texture

enum DX12_TextureUsage{
	DX12_TextureUsage_ReadOnly = DataHub::TextureUsage_ReadOnly,
	DX12_TextureUsage_RTV = DataHub::TextureUsage_RT,
	DX12_TextureUsage_DSV = DataHub::TextureUsage_DS,
	DX12_TextureUsage_UAV = DataHub::TextureUsage_Compute,
};


struct DX12_TextureLoaded{
    ComPtr<ID3D12Resource> Tex;
	UINT16 ArraySize;
	UINT16 MipLevels;
	DXGI_FORMAT Format;
	D3D12_RESOURCE_DIMENSION Dimension;
	bool IsCube;
};
typedef DX12_TextureLoaded DX12_Texture;

struct DX12_TextureInstant{
    ComPtr<ID3D12Resource> Tex;

	DX12_TextureUsage usage;
};


struct DX12_InstantLogical{
	uint32_t firstUse;
	uint32_t lastUse;
	uint32_t ownerActionIdx;
	uint32_t readDepth;
	uint16_t physicalIdx;
};

#define TEX_INSTANT_NONE UINT16_MAX
#define TEX_INSTANT_WANT (UINT16_MAX - 1)

#define INSTANT_SLOT_MAX (RENDER_TARGET_MAX + 1)
#define INSTANT_SLOT_DS RENDER_TARGET_MAX
#define CLEAR_MASK_AREA_SHIFT 15

#pragma endregion


#pragma region ResourceRefs

struct DX12_MeshView{
	D3D12_VERTEX_BUFFER_VIEW VBV = {};
	D3D12_INDEX_BUFFER_VIEW IBV = {};		// R16_UINT
	std::vector<DX12_SubMesh> subMeshes;	// 최소 1개
};


#define CTEX_COMBINED_SIZE TEXPROP_SLOT_COUNT

struct DX12_CombinedTextureView{
	UINT RVHeapIndex;
};
typedef DX12_CombinedTextureView DX12_CTexView;

struct DX12_SingleTextureView{
	UINT RVHeapIndex;
};
typedef DX12_SingleTextureView DX12_STexView;

struct DX12_WritableTextureView{
	UINT VHeapIndex = UINT_MAX;		// 최댓값 빈값용으로 새김
};
typedef DX12_WritableTextureView DX12_WTexView;


struct DX12_WritableTextureRef{
	DX12_TextureUsage usage = DX12_TextureUsage_ReadOnly;
	uint16_t idx = 0;
};
typedef DX12_WritableTextureRef DX12_WTexRef;


#define DYNAMIC_UPLOAD_NONE UINT16_MAX

struct DX12_DynamicUpload{
	ComPtr<ID3D12Resource> Upload;
	BYTE* mapped = nullptr;
	UINT64 slotSize = 0;
	UINT subCount = 0;
};


struct DX12_BufferView{
	D3D12_GPU_VIRTUAL_ADDRESS address = 0;
};

#pragma endregion


#pragma region PSOVariant

#define SHADER_VARIANT_NONE 0
#define SHADER_VARIANT_PS_ALPHACLIP 0x80
struct DX12_CompiledShader{
	ShaderID shaderId;
	uint8_t variant;
	bool failed;
	uint8_t texTypes[CTEX_COMBINED_SIZE];
	ComPtr<IDxcBlob> blob;
};

struct DX12_RenderOutputSignature{
	UINT64 RTFormats;
	UINT64 RTBlendNDSFormat;
};
typedef DX12_RenderOutputSignature DX12_OutputSignature;

struct DX12_OutputSignatureDesc{
	DXGI_FORMAT rtFormats[RENDER_TARGET_MAX];
	DataHub::Action_Output_BlendOption rtBlendOpts[RENDER_TARGET_MAX];
	DXGI_FORMAT dsFormat;
	DataHub::Action_Output_DepthOption dsOpt;
	uint8_t sampleCount;
	DataHub::Action_OutputLayout outputLayout;
};

#define OUTSIG_RTFORMAT_BITS	8
#define OUTSIG_RTBLEND_BITS		3
#define OUTSIG_DSFORMAT_SHIFT	(OUTSIG_RTBLEND_BITS * RENDER_TARGET_MAX)
#define OUTSIG_DSOPT_SHIFT		(OUTSIG_DSFORMAT_SHIFT + 8)
#define OUTSIG_SAMPLE_SHIFT		(OUTSIG_DSOPT_SHIFT + 8)
#define OUTSIG_LAYOUT_SHIFT		(OUTSIG_SAMPLE_SHIFT + 8)


#define OUTPUT_SIGNATURE_MAX 32
#define OUTPUT_SIGNATURE_INVALID 0

// PSOID + OutputSigID -> psoVariant
struct DX12_PSOGenerator{
	PSOBody psoBody;
	ComPtr<ID3D12PipelineState> psoVariants[OUTPUT_SIGNATURE_MAX];
};


struct DX12_ComputePSO{
	ComPtr<ID3D12PipelineState> pso;
	bool failed;
};

#pragma endregion

#pragma endregion


#pragma region RootSignature

struct DX12_LayerTexSlotInfo
{
	UINT shaderRegister;
	DataHub::TextureType textureType;
	uint16_t defaultTexId;
};

constexpr size_t LAYER_TEX_SLOT_MAX = 8;

constexpr DX12_LayerTexSlotInfo LAYER_TEX_SLOT_INFOS[LAYER_TEX_SLOT_MAX] =
{
	{ 0, DataHub::TextureType_Cube,	DEFAULT_TEX_NONE_CUBE },
	{ 1, DataHub::TextureType_Cube,	DEFAULT_TEX_NONE_CUBE },
	{ 2, DataHub::TextureType_2D,	DEFAULT_TEX_NONE_SHADOW },
	{ 3, DataHub::TextureType_2D,	DEFAULT_TEX_NONE_SHADOW },
	{ 4, DataHub::TextureType_2D,	DEFAULT_TEX_BRDF_LUT },
	{ 5, DataHub::TextureType_2D,	DEFAULT_TEX_TRANSPARENT },
	{ 6, DataHub::TextureType_3D,	DEFAULT_TEX_NONE_VOLUME },
	{ 7, DataHub::TextureType_3D,	DEFAULT_TEX_NONE_VOLUME },
};
static_assert(LAYER_TEX_SLOT_MAX <= 8, "레이어 텍스처 칸 수가 가림 마스크 (layerTexHideMask, 8 비트) 를 넘음");

static_assert(sizeof(DataHub::ShadowPreset_Entry) == 96 && sizeof(DataHub::DataBox_RenderShadowPreset) == 96 * (RENDER_SHADOW_PRESET_LOCAL_MAX + 1),
	"그림자 프리셋 배치가 셰이더 (registers_graphics.hlsli 의 ShadowPresetEntry / SHADOW_PRESET_ENTRY_MAX) 와 다름");
static_assert((RENDER_SHADOW_PRESET_MAX * sizeof(DataHub::DataBox_RenderShadowPreset)) % 256 == 0,
	"레이어 그림자 프리셋 묶음이 256 배수가 아님 (RENDER_SHADOW_PRESET_MAX 는 8 의 배수로)");

enum DX12_RootParam
{
	RootParam_ObjectCB0			= 0,								// b0~b4 space3 : 물체 칸 k = ObjectCB0 + k (DRAWREQ_DATABOX_MAX 개, CBV 2 DWORD 씩)
	RootParam_CTexTable			= RootParam_ObjectCB0 + DRAWREQ_DATABOX_MAX,	// t0.. space1 : CTex 언바운드 테이블 (1)
	RootParam_ObjectSB0,											// t0~t4 space3 : 물체 칸의 구조버퍼 k = ObjectSB0 + k (DRAWREQ_DATABOX_MAX 개, 루트 SRV 2 DWORD 씩). 칸 tid 가 DataBoxType_CSBuffer 또는 구조버퍼 타입 데이터박스면 bk 대신 tk
	RootParam_InstantSR0		= RootParam_ObjectSB0 + DRAWREQ_DATABOX_MAX,	// t0~t8 space0 : 선행 출력 인스턴트, 1칸 테이블 x 9 (칸 s = InstantSR0 + s)
	RootParam_ActionCB			= RootParam_InstantSR0 + INSTANT_SLOT_MAX,	// b0 space2 : 액션 데이터 (2)
	RootParam_LayerDataCB,											// b0 space1 : 레이어 데이터 (2)
	RootParam_ConditionCB,											// b0 space0 : 카메라 등 (2)
	RootParam_LightCB,												// b1 space0 : 조명 64 (2)
	RootParam_LayerTex0,											// t0~t7 space4 : 레이어 전역 텍스처, 1칸 테이블 x 8 (칸 s = LayerTex0 + s, 레지스터 / 차원 / 기본값은 LAYER_TEX_SLOT_INFOS)
	RootParam_ShadowPresetSB	= RootParam_LayerTex0 + LAYER_TEX_SLOT_MAX,	// t8 space4 : 레이어 그림자 프리셋 묶음 (루트 SRV 2 DWORD)
	RootParam_LayerCustomSB,										// t9 space4 : 레이어 자율 구조버퍼 칸 (루트 SRV 2 DWORD). 자리만 뚫어둠: 아직 아무것도 안 묶임
	RootParam_Constants,											// b4 space0 : 루트 상수 4 DWORD (배경 틴트 등)
	RootParam_Viewports,											// b5 space0 : 뷰포트 루트 상수 8 DWORD (액션 뷰포트 4 + 레이어 뷰포트 4, 각각 xy = 원점 / zw = 크기, 픽셀)
	RootParam_Count,
};
static_assert(DRAWREQ_DATABOX_MAX * 4 + 1 + INSTANT_SLOT_MAX + 8 + LAYER_TEX_SLOT_MAX + 4 + 12 <= 64,
	"디폴트 루트 시그니처가 64 DWORD 를 넘음 (물체 칸 하나 = CBV 2 + SRV 2, DRAWREQ_DATABOX_MAX 는 5 가 한계)");

enum DX12_RootParamCompute
{
	RootParamCS_ReadBuffer0		= 0,												// t0~t3 space0 : 읽기 버퍼 k = ReadBuffer0 + k (COMPUTE_BINDING_MAX 개, 루트 SRV 2 DWORD 씩)
	RootParamCS_WriteBuffer0	= RootParamCS_ReadBuffer0 + COMPUTE_BINDING_MAX,	// u0~u3 space0 : 쓰기 버퍼 (루트 UAV 2 DWORD 씩)
	RootParamCS_ReadTex0		= RootParamCS_WriteBuffer0 + COMPUTE_BINDING_MAX,	// t0~t3 space1 : 읽기 텍스처 1칸 테이블 x 4 (STex)
	RootParamCS_WriteTex0		= RootParamCS_ReadTex0 + COMPUTE_BINDING_MAX,		// u0~u3 space1 : 쓰기 텍스처 1칸 테이블 x 4 (WTex, usage Compute)
	RootParamCS_InstantSR0		= RootParamCS_WriteTex0 + COMPUTE_BINDING_MAX,		// t0~t8 space2 : 선행 출력 인스턴트 1칸 테이블 x 9
	RootParamCS_ActionCB		= RootParamCS_InstantSR0 + INSTANT_SLOT_MAX,		// b0 space2 : 액션 데이터 (2)
	RootParamCS_LayerDataCB,														// b0 space1 : 레이어 데이터 (2)
	RootParamCS_ConditionCB,														// b0 space0 : 카메라 등 (2)
	RootParamCS_LightCB,															// b1 space0 : 조명 64 (2), 그래픽스와 같은 자리
	RootParamCS_ShadowPresetSB,														// t8 space4 : 레이어 그림자 프리셋 묶음 (루트 SRV 2), 그래픽스와 같은 자리
	RootParamCS_LayerCustomSB,														// t9 space4 : 레이어 자율 구조버퍼 칸 (루트 SRV 2), 그래픽스와 같은 자리. 자리만 뚫어둠: 아직 아무것도 안 묶임
	RootParamCS_ActionSB,															// t0 space3 : 구조버퍼 타입 액션 데이터 (루트 SRV 2 DWORD), 이때 b0 space2 는 안 묶임
	RootParamCS_ExtCB0,																// b0~b4 space3 : 확장 칸 k = ExtCB0 + k (DRAWREQ_DATABOX_MAX 개, CBV 2 DWORD 씩), 그래픽스 물체 칸과 같은 자리
	RootParamCS_Count = RootParamCS_ExtCB0 + DRAWREQ_DATABOX_MAX,
};

#pragma endregion


#pragma region RenderData

struct DX12_RenderData{
	uint32_t CBAreaIndex;
};

#pragma endregion



#pragma region RenderAction

#pragma region RenderRequest

struct DX12_RenderRequestProxy{
	RenderID renderId;
	uint32_t requestIdx;
};

struct DX12_RenderDrawData{
	RenderID renderId;
	MeshID meshId;
	SubMeshID subMeshId;
	DX12_RenderData datas[DRAWREQ_DATABOX_MAX];
};

#pragma endregion


#pragma region Barrier

enum DX12_BarrierTarget{
	DX12_BarrierTarget_Loaded,		// id = texId
	DX12_BarrierTarget_RTInstant,	// id = 인스턴트 인덱스
	DX12_BarrierTarget_DSInstant,
	DX12_BarrierTarget_Buffer,		// id = csBufferId
};


struct DX12_ActionBarrier{
	uint16_t id;
	DX12_BarrierTarget target;
	D3D12_RESOURCE_STATES before;
	D3D12_RESOURCE_STATES after;
};

#pragma endregion


enum DX12_RenderActionType{
	DX12_RenderActionType_Draw,
	DX12_RenderActionType_Edit,
	DX12_RenderActionType_Compute,
	DX12_RenderActionType_Builtin,
};

// TODO 아직 커스텀 모드, 그래프 노드분석은 미구현
struct DX12_RenderActionNode{
	uint32_t nodeDepth;
	ActionID actionId;
};

enum DX12_BuiltinActionId : uint32_t{
	DX12_BuiltinActionId_Base = 0,
	DX12_BuiltinActionId_PreComputeFront0,
	DX12_BuiltinActionId_PreCompute0 = DX12_BuiltinActionId_PreComputeFront0 + (RENDER_BUILTIN_PRECOMPUTE_MAX - RENDER_BUILTIN_PRECOMPUTE_BASE_MAX),
	DX12_BuiltinActionId_EarlyZ = DX12_BuiltinActionId_PreCompute0 + RENDER_BUILTIN_PRECOMPUTE_BASE_MAX,
	DX12_BuiltinActionId_GBuffer,
	DX12_BuiltinActionId_Pick,
	DX12_BuiltinActionId_AO,
	DX12_BuiltinActionId_AOBlur,
	DX12_BuiltinActionId_GlobalSDW0,
	DX12_BuiltinActionId_LocalSDW0 = DX12_BuiltinActionId_GlobalSDW0 + RENDER_BUILTIN_CSM_MAX,
	DX12_BuiltinActionId_FogCompute0 = DX12_BuiltinActionId_LocalSDW0 + RENDER_BUILTIN_LOCAL_SDW_MAX,
	DX12_BuiltinActionId_OPQ = DX12_BuiltinActionId_FogCompute0 + RENDER_BUILTIN_FOG_COMPUTE_MAX,
	DX12_BuiltinActionId_Lighting,
	DX12_BuiltinActionId_Background,
	DX12_BuiltinActionId_Fog,
	DX12_BuiltinActionId_TP,
	DX12_BuiltinActionId_PP0,
	DX12_BuiltinActionId_SC = DX12_BuiltinActionId_PP0 + RENDER_BUILTIN_PP_MAX,
	DX12_BuiltinActionId_Debug,
	DX12_BuiltinActionId_DebugMask,
	DX12_BuiltinActionId_DebugHighlight,

	DX12_BuiltinActionId_Count,
};

inline static uint32_t GetPreComputeSlot(uint32_t actionId)
{
	if (actionId >= DX12_BuiltinActionId_PreCompute0)
		return actionId - DX12_BuiltinActionId_PreCompute0;

	return actionId - DX12_BuiltinActionId_PreComputeFront0 + RENDER_BUILTIN_PRECOMPUTE_BASE_MAX;
}


#define CS_SLOT_WRITE0 0
#define CS_SLOT_READ0 COMPUTE_BINDING_MAX

struct DX12_RenderAction
{
	// --- Action Header ---
	DX12_RenderActionType actionType;
	DataHub::BuiltinActionType builtinType;
	DataHub::RenderIDType renderIdType;
	
	D3D12_VIEWPORT viewport;
	D3D12_RECT scissorRect;

	// --- I/O states ---
	OutputSignatureID outputSigId;
	DataHub::Action_OutputLayout outputLayout;

	std::array<uint16_t, INSTANT_SLOT_MAX> slotIds;
	uint16_t slotFlags;
	std::array<uint16_t, INSTANT_SLOT_MAX> srInstantIdx;
	std::array<uint16_t, INSTANT_SLOT_MAX> copySrcInstantIdx;

	bool dsReadOnly;

	uint16_t clearMask;
	uint8_t layerTexHideMask;

	std::vector<DX12_ActionBarrier> beginBarriers;
	std::vector<DX12_ActionBarrier> endBarriers;

	std::vector<DX12_ActionBarrier> errorCopyBarriers;

	// --- Action Data / Data Info ---
	DataHub::DataBoxTID actionDataTid;
	DX12_RenderData actionRenderData;

	std::array<DataHub::DataBoxTID, DRAWREQ_DATABOX_MAX> dataTids;
};

#pragma endregion


#pragma region RenderLayer

#define LAYER_COMPOSITE_NONE UINT16_MAX

struct DX12_RenderLayer
{
	// --- Layer Header ---
	TexID bgTexId;
	bool bgIsCube;
	float bgColor[4];
	float viewport[4];
	TexID layerTexIds[LAYER_TEX_SLOT_MAX];
	TexID compositeTexId;

	// --- Layer Data ---
	DX12_RenderData conditionRenderData;
	DX12_RenderData lightRenderData;
	DX12_RenderData shadowPresetRenderData;

	DataHub::DataBoxTID layerDataTid;
	DX12_RenderData layerRenderData;

	// --- Action Graph ---
	std::vector<DX12_RenderActionNode> renderActionNodeList;
	std::vector<DX12_RenderAction> renderActionList;

	std::vector<std::vector<DX12_ActionBarrier>> depthBarrierLists;
	std::vector<DX12_ActionBarrier> finalBarriers;

	uint16_t rtInstantCount;
	uint16_t dsInstantCount;

	uint16_t rtInstantOffset;
	uint16_t dsInstantOffset;

	// --- Draw Data ---
	std::vector<std::vector<DX12_RenderRequestProxy>> actionRenderRequestList;
	std::vector<std::vector<DX12_RenderDrawData>> actionSortedRenderDataList;
};

#pragma endregion


#pragma region RenderFrame

struct DX12_RenderFrame
{
	std::vector<DX12_RenderLayer> layerList;
	
	uint16_t rtInstantNeedCount;
	uint16_t dsInstantNeedCount;

	bool frameInvalidated;
};
typedef DX12_RenderFrame DX12_RenderCanvas;

#pragma endregion


#pragma region Readback

struct DX12_ReadbackEntry
{
	TexID texId;
	D3D12_RESOURCE_STATES homeState;
	D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
	UINT rowCount;
	UINT64 rowSize;
};

#pragma endregion


#pragma region RenderRecord

struct DX12_RecordState
{
	D3D12_GPU_DESCRIPTOR_HANDLE boundSRs[INSTANT_SLOT_MAX];
	D3D12_GPU_DESCRIPTOR_HANDLE boundLayerTexSRs[LAYER_TEX_SLOT_MAX];
	D3D12_CPU_DESCRIPTOR_HANDLE boundRTVs[RENDER_TARGET_MAX];
	D3D12_CPU_DESCRIPTOR_HANDLE boundDSV;
	UINT boundRTVCount;
	D3D12_VIEWPORT boundViewport;
	D3D12_RECT boundScissor;
	D3D_PRIMITIVE_TOPOLOGY boundTopology;
};

enum DX12_RecordSegmentFlag : uint8_t
{
	RecordSegmentFlag_SkipActionHead	= 1 << 0,
	RecordSegmentFlag_SkipActionTail	= 1 << 1,
	RecordSegmentFlag_LayerEnd			= 1 << 2,
};

struct DX12_RecordSegment
{
	uint16_t layerIndex;
	uint16_t actionBegin;
	uint16_t actionEnd;
	uint16_t depthGroupBegin;
	uint32_t drawBegin;
	uint32_t drawEnd;
	uint8_t flags;
};

#pragma endregion


#pragma region AsyncLoad

struct DX12_AsyncLoadBatch
{
	std::vector<std::pair<MeshID, DataHub::Mesh>> meshSrcList;
	std::vector<std::pair<TexID, DataHub::Texture>> texSrcList;
	std::vector<std::pair<CSBufferID, DataHub::ComputeBuffer>> csBufferSrcList;

	std::vector<DX12_Mesh> meshList;
	std::vector<DX12_MeshView> meshViewList;
	std::vector<DX12_Texture> textureList;
	std::vector<DX12_Buffer> csBufferList;
	std::vector<DX12_BufferView> csBufferViewList;

	std::vector<ComPtr<ID3D12Resource>> uploadBufferList;
	std::vector<DataHub::RenderReport> reportList;
};

#pragma endregion

#pragma endregion



#pragma region Profile

#if RENDER_PROFILE_MODE == RENDER_PROFILE_ENABLE

#define PROFILE_WINDOW_FRAMES 120

enum DX12_ProfileSection
{
	ProfileSection_ReadTransferBox,
	ProfileSection_SortRenderId,
	ProfileSection_GetConditionData,
	ProfileSection_GetData,
	ProfileSection_WaitGPU,
	ProfileSection_UploadData,
	ProfileSection_SketchEtc,
	ProfileSection_Record,
	ProfileSection_Execute,
	ProfileSection_Present,
	ProfileSection_Release,
	ProfileSection_Count
};

inline static void GetActionMarkerName(uint32_t actionId, wchar_t* out, size_t outCount)
{
	if (actionId >= DX12_BuiltinActionId_Count)				swprintf_s(out, outCount, L"Action %u", actionId);
	else if (actionId >= DX12_BuiltinActionId_DebugHighlight)	swprintf_s(out, outCount, L"DebugHighlight");
	else if (actionId >= DX12_BuiltinActionId_DebugMask)	swprintf_s(out, outCount, L"DebugMask");
	else if (actionId >= DX12_BuiltinActionId_Debug)		swprintf_s(out, outCount, L"Debug");
	else if (actionId >= DX12_BuiltinActionId_SC)			swprintf_s(out, outCount, L"SC");
	else if (actionId >= DX12_BuiltinActionId_PP0)			swprintf_s(out, outCount, L"PP %u", actionId - DX12_BuiltinActionId_PP0);
	else if (actionId >= DX12_BuiltinActionId_TP)			swprintf_s(out, outCount, L"TP");
	else if (actionId >= DX12_BuiltinActionId_Fog)			swprintf_s(out, outCount, L"Fog");
	else if (actionId >= DX12_BuiltinActionId_Background)	swprintf_s(out, outCount, L"Background");
	else if (actionId >= DX12_BuiltinActionId_Lighting)		swprintf_s(out, outCount, L"Lighting");
	else if (actionId >= DX12_BuiltinActionId_OPQ)			swprintf_s(out, outCount, L"OPQ");
	else if (actionId >= DX12_BuiltinActionId_FogCompute0)	swprintf_s(out, outCount, L"FogCompute %u", actionId - DX12_BuiltinActionId_FogCompute0);
	else if (actionId >= DX12_BuiltinActionId_LocalSDW0)	swprintf_s(out, outCount, L"LocalSDW %u", actionId - DX12_BuiltinActionId_LocalSDW0);
	else if (actionId >= DX12_BuiltinActionId_GlobalSDW0)	swprintf_s(out, outCount, L"GlobalSDW %u", actionId - DX12_BuiltinActionId_GlobalSDW0);
	else if (actionId >= DX12_BuiltinActionId_AOBlur)		swprintf_s(out, outCount, L"AOBlur");
	else if (actionId >= DX12_BuiltinActionId_AO)			swprintf_s(out, outCount, L"AO");
	else if (actionId >= DX12_BuiltinActionId_Pick)			swprintf_s(out, outCount, L"Pick");
	else if (actionId >= DX12_BuiltinActionId_GBuffer)		swprintf_s(out, outCount, L"GBuffer");
	else if (actionId >= DX12_BuiltinActionId_EarlyZ)		swprintf_s(out, outCount, L"EarlyZ");
	else if (actionId >= DX12_BuiltinActionId_PreComputeFront0)	swprintf_s(out, outCount, L"PreCompute %u", GetPreComputeSlot(actionId));
	else													swprintf_s(out, outCount, L"Base");
}

#define PROFILE_START()					ProfileStart()
#define PROFILE_LAP(section)			ProfileLap(section)
#define PROFILE_COUNT_DRAW(count)		profileDrawCount += (UINT64)(count)
#define PROFILE_FRAME_END()				ProfileFrameEnd()
#define PROFILE_MARK_BEGIN(cmd, name)	(cmd)->BeginEvent(0, (name), (UINT)((wcslen(name) + 1) * sizeof(wchar_t)))
#define PROFILE_MARK_END(cmd)			(cmd)->EndEvent()

#else

#define PROFILE_START()
#define PROFILE_LAP(section)
#define PROFILE_COUNT_DRAW(count)
#define PROFILE_FRAME_END()
#define PROFILE_MARK_BEGIN(cmd, name)
#define PROFILE_MARK_END(cmd)

#endif

#pragma endregion



#pragma region Helper

#define RENDER_DEBUG_CHECK (RENDER_DEBUG_OUTPUT_MODE == RENDER_DEBUG_OUTPUT_ENABLE)

inline static void DebugReport(DataHub::RenderReportKind kind, const wchar_t* msg)
{
#if RENDER_DEBUG_OUTPUT_MODE == RENDER_DEBUG_OUTPUT_ENABLE
	OutputDebugStringW(msg);
	OutputDebugStringW(L"\n");
#endif
#if RENDER_REPORT_SEND_MODE == RENDER_REPORT_SEND_ENABLE
	DataHub::RenderReportList.push_back({ kind, msg });
#endif
#ifdef _DEBUG
	if (kind == DataHub::RenderReport_Invariant)
		__debugbreak();
#endif
}

inline static void LoadReport(DX12_AsyncLoadBatch* asyncBatch, DataHub::RenderReportKind kind, const wchar_t* msg)
{
	if (asyncBatch != nullptr)
		asyncBatch->reportList.push_back({ kind, msg });
	else
		DebugReport(kind, msg);
}


inline static DXGI_FORMAT GetDSVFormat(DXGI_FORMAT resFormat)
{
	switch (resFormat)
	{
	case DXGI_FORMAT_R24G8_TYPELESS:		return DXGI_FORMAT_D24_UNORM_S8_UINT;
	case DXGI_FORMAT_R32_TYPELESS:			return DXGI_FORMAT_D32_FLOAT;
	case DXGI_FORMAT_R32G8X24_TYPELESS:		return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
	case DXGI_FORMAT_R16_TYPELESS:			return DXGI_FORMAT_D16_UNORM;
	default:								return resFormat;
	}
}

inline static DXGI_FORMAT GetSRVFormat(DXGI_FORMAT resFormat)
{
	switch (resFormat)
	{
	case DXGI_FORMAT_R24G8_TYPELESS:		return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	case DXGI_FORMAT_R32_TYPELESS:			return DXGI_FORMAT_R32_FLOAT;
	case DXGI_FORMAT_R32G8X24_TYPELESS:		return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
	case DXGI_FORMAT_R16_TYPELESS:			return DXGI_FORMAT_R16_UNORM;
	default:								return resFormat;
	}
}

inline static D3D12_CLEAR_FLAGS GetDSClearFlags(DXGI_FORMAT dsvFormat)
{
	switch (dsvFormat)
	{
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:	return D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL;
	default:								return D3D12_CLEAR_FLAG_DEPTH;
	}
}

inline static D3D12_DSV_FLAGS GetDSVReadOnlyFlags(DXGI_FORMAT dsvFormat)
{
	switch (dsvFormat)
	{
	case DXGI_FORMAT_D24_UNORM_S8_UINT:
	case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:	return D3D12_DSV_FLAG_READ_ONLY_DEPTH | D3D12_DSV_FLAG_READ_ONLY_STENCIL;
	default:								return D3D12_DSV_FLAG_READ_ONLY_DEPTH;
	}
}



inline bool IsOutInstant(const DX12_RenderAction& action, size_t slot)
{
	return action.actionType != DX12_RenderActionType_Compute && ((action.slotFlags >> slot) & 1) != 0;
}

inline uint16_t OutInstantIdx(const DX12_RenderAction& action, size_t slot)
{
	return IsOutInstant(action, slot) ? action.slotIds[slot] : (uint16_t)TEX_INSTANT_NONE;
}

inline TexID OutTexId(const DX12_RenderAction& action, size_t slot)
{
	if (action.actionType == DX12_RenderActionType_Compute || IsOutInstant(action, slot))
		return 0;

	return action.slotIds[slot];
}

inline void SetOutInstant(DX12_RenderAction& action, size_t slot, uint16_t instIdx)
{
	if (instIdx == TEX_INSTANT_NONE)
	{
		action.slotIds[slot] = 0;
		action.slotFlags &= (uint16_t)~(1u << slot);
	}
	else
	{
		action.slotIds[slot] = instIdx;
		action.slotFlags |= (uint16_t)(1u << slot);
	}
}

inline void SetOutTex(DX12_RenderAction& action, size_t slot, TexID texId)
{
	action.slotIds[slot] = texId;
	action.slotFlags &= (uint16_t)~(1u << slot);
}

inline bool IsCSTexture(const DX12_RenderAction& action, size_t slot)
{
	return ((action.slotFlags >> slot) & 1) != 0;
}

inline void SetCSBinding(DX12_RenderAction& action, size_t slot, uint16_t id, bool isTexture)
{
	action.slotIds[slot] = id;
	if (isTexture)
		action.slotFlags |= (uint16_t)(1u << slot);
	else
		action.slotFlags &= (uint16_t)~(1u << slot);
}


inline static DX12_OutputSignature PackOutputSignature(const DX12_OutputSignatureDesc& desc)
{
	DX12_OutputSignature sig = {};

	for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
	{
		sig.RTFormats |= (UINT64)((UINT32)desc.rtFormats[r] & 0xFF) << (r * OUTSIG_RTFORMAT_BITS);
		sig.RTBlendNDSFormat |= (UINT64)((UINT32)desc.rtBlendOpts[r] & 0x7) << (r * OUTSIG_RTBLEND_BITS);
	}

	sig.RTBlendNDSFormat |= (UINT64)((UINT32)desc.dsFormat & 0xFF) << OUTSIG_DSFORMAT_SHIFT;
	sig.RTBlendNDSFormat |= (UINT64)((UINT32)desc.dsOpt & 0xFF) << OUTSIG_DSOPT_SHIFT;
	sig.RTBlendNDSFormat |= (UINT64)desc.sampleCount << OUTSIG_SAMPLE_SHIFT;
	sig.RTBlendNDSFormat |= (UINT64)((UINT32)desc.outputLayout & 0xFF) << OUTSIG_LAYOUT_SHIFT;

	return sig;
}

inline static DX12_OutputSignatureDesc UnpackOutputSignature(const DX12_OutputSignature& sig)
{
	DX12_OutputSignatureDesc desc = {};

	for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
	{
		desc.rtFormats[r] = (DXGI_FORMAT)((sig.RTFormats >> (r * OUTSIG_RTFORMAT_BITS)) & 0xFF);
		desc.rtBlendOpts[r] = (DataHub::Action_Output_BlendOption)((sig.RTBlendNDSFormat >> (r * OUTSIG_RTBLEND_BITS)) & 0x7);
	}

	desc.dsFormat = (DXGI_FORMAT)((sig.RTBlendNDSFormat >> OUTSIG_DSFORMAT_SHIFT) & 0xFF);
	desc.dsOpt = (DataHub::Action_Output_DepthOption)((sig.RTBlendNDSFormat >> OUTSIG_DSOPT_SHIFT) & 0xFF);
	desc.sampleCount = (uint8_t)((sig.RTBlendNDSFormat >> OUTSIG_SAMPLE_SHIFT) & 0xFF);
	desc.outputLayout = (DataHub::Action_OutputLayout)((sig.RTBlendNDSFormat >> OUTSIG_LAYOUT_SHIFT) & 0xFF);

	return desc;
}

#pragma endregion

}
