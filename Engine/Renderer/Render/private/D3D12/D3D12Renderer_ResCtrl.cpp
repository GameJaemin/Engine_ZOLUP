#include "D3D12Renderer.h"

#include "D3D12Core.h"
#include "ThreadAllocator.h"

#ifdef _DEBUG
#include <comdef.h>
#endif


namespace Hakko
{

using namespace std;


#pragma region Helper

static bool RemoveIdInLUT(
	unordered_map<DataHub::HashedString, uint16_t>& LUT,
	uint16_t id)
{
	for (auto it = LUT.begin(); it != LUT.end(); ++it)
	{
		if (it->second == id)
		{
			LUT.erase(it);
			return true;
		}
	}

	return false;
}

static bool SwapAndRemoveIdInLUT(
	unordered_map<DataHub::HashedString, uint16_t>& LUT, 
	uint16_t id, uint16_t idOrigin)
{
	const bool removed = RemoveIdInLUT(LUT, id);

	bool moved = false;
	for (auto it = LUT.begin(); it != LUT.end(); ++it)
	{
		if (it->second == idOrigin)
		{
			it->second = id;
			moved = true;
			break;
		}
	}

	return removed && moved;
}

static void DetachIdInLUT(
	unordered_map<DataHub::HashedString, uint16_t>& LUT,
	uint16_t id)
{
	for (auto it = LUT.begin(); it != LUT.end(); ++it)
	{
		if (it->second == id)
		{
			LUT.erase(it);

			DataHub::HashedString key = DataHub::HashString("#detached") + id;
			while (LUT.contains(key))
				key++;

			LUT.emplace(key, id);
			return;
		}
	}
}


static void RemoveCTexRef(vector<vector<pair<CTexID, uint8_t>>>& refList, CTexID cTexId)
{
	for (auto& refs : refList)
	{
		for (size_t i = 0; i < refs.size(); )
		{
			if (refs[i].first == cTexId)
				refs.erase(refs.begin() + i);
			else
				i++;
		}
	}
}

static void SwapCTexRef(vector<vector<pair<CTexID, uint8_t>>>& refList, CTexID a, CTexID b)
{
	for (auto& refs : refList)
	{
		for (auto& ref : refs)
		{
			if (ref.first == a)
				ref.first = b;
			else if (ref.first == b)
				ref.first = a;
		}
	}
}


static void FillTextureSRVDesc(const DX12_Texture& texInfo, D3D12_SHADER_RESOURCE_VIEW_DESC& desc)
{
	desc = {};
	desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	desc.Format = GetSRVFormat(texInfo.Format);
	desc.Texture2D.MipLevels = texInfo.MipLevels;

	if (texInfo.ArraySize > 1)
	{
		if (texInfo.IsCube)
		{
			if (texInfo.ArraySize > 6)
				desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
			else
				desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
		}
		else
		{
			switch (texInfo.Dimension)
			{
			default:
			case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
				desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;	break;

			case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
				desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1DARRAY;	break;

			case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
				desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;			break;
			}
		}
	}
	else
	{
		switch (texInfo.Dimension)
		{
		default:
		case D3D12_RESOURCE_DIMENSION_TEXTURE2D:
			desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;		break;

		case D3D12_RESOURCE_DIMENSION_TEXTURE1D:
			desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1D;		break;

		case D3D12_RESOURCE_DIMENSION_TEXTURE3D:
			desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;		break;
		}
	}

	switch (desc.ViewDimension)
	{
	case D3D12_SRV_DIMENSION_TEXTURE2DARRAY:
		desc.Texture2DArray.ArraySize = texInfo.ArraySize;		break;

	case D3D12_SRV_DIMENSION_TEXTURE1DARRAY:
		desc.Texture1DArray.ArraySize = texInfo.ArraySize;		break;

	case D3D12_SRV_DIMENSION_TEXTURECUBEARRAY:
		desc.TextureCubeArray.NumCubes = texInfo.ArraySize / 6;	break;
	}
}


static const UINT DEFAULT_BRDF_LUT_SIZE = 64;
static const UINT DEFAULT_BRDF_LUT_SAMPLE_COUNT = 256;

static void IntegrateEnvBRDF(float NdotV, float rough, float& scale, float& bias)
{
	const float alpha = rough * rough;
	const float a2 = alpha * alpha;
	const float k = alpha * 0.5f;

	const float Vx = sqrtf(1.0f - NdotV * NdotV);
	const float Vz = NdotV;

	float scaleSum = 0.0f;
	float biasSum = 0.0f;

	for (UINT i = 0; i < DEFAULT_BRDF_LUT_SAMPLE_COUNT; i++)
	{
		uint32_t bits = i;
		bits = (bits << 16) | (bits >> 16);
		bits = ((bits & 0x55555555u) << 1) | ((bits & 0xAAAAAAAAu) >> 1);
		bits = ((bits & 0x33333333u) << 2) | ((bits & 0xCCCCCCCCu) >> 2);
		bits = ((bits & 0x0F0F0F0Fu) << 4) | ((bits & 0xF0F0F0F0u) >> 4);
		bits = ((bits & 0x00FF00FFu) << 8) | ((bits & 0xFF00FF00u) >> 8);

		const float u1 = (float)i / (float)DEFAULT_BRDF_LUT_SAMPLE_COUNT;
		const float u2 = (float)bits * 2.3283064365386963e-10f;

		const float phi = 6.28318530718f * u1;
		const float cosTheta = sqrtf((1.0f - u2) / (1.0f + (a2 - 1.0f) * u2));
		const float sinTheta = sqrtf(1.0f - cosTheta * cosTheta);

		const float Hx = sinTheta * cosf(phi);
		const float Hz = cosTheta;

		const float VdotH = Vx * Hx + Vz * Hz;
		const float NdotL = 2.0f * VdotH * Hz - Vz;

		if (NdotL <= 0.0f || VdotH <= 0.0f || Hz <= 0.0f)
			continue;

		const float gv = NdotV / (NdotV * (1.0f - k) + k);
		const float gl = NdotL / (NdotL * (1.0f - k) + k);
		const float gVis = gv * gl * VdotH / (Hz * NdotV);

		const float f1 = 1.0f - VdotH;
		const float fc = f1 * f1 * f1 * f1 * f1;

		scaleSum += (1.0f - fc) * gVis;
		biasSum += fc * gVis;
	}

	scale = scaleSum / (float)DEFAULT_BRDF_LUT_SAMPLE_COUNT;
	bias = biasSum / (float)DEFAULT_BRDF_LUT_SAMPLE_COUNT;

	if (scale > 1.0f)
		scale = 1.0f;
	if (bias > 1.0f)
		bias = 1.0f;
}


static uint8_t ShaderVariantVS(DataHub::VertexType vertexType)
{
	return (uint8_t)vertexType + 1;
}

static uint8_t ShaderVariantPS(DataHub::Action_OutputLayout layout, bool alphaClip)
{
	return (uint8_t)((uint8_t)layout | (alphaClip ? SHADER_VARIANT_PS_ALPHACLIP : 0));
}


static const DXGI_FORMAT MESH_INDEX_FORMAT = DXGI_FORMAT_R32_UINT;
static_assert(sizeof(DataHub::VIndex) == 4, "MESH_INDEX_FORMAT 은 허브 VIndex 크기와 같이 바뀌어야 함");


static DXGI_FORMAT ToDXGI(DataHub::TextureReadFormat f)
{
    switch (f) {
    case DataHub::TextureReadFormat::R8_UNorm:             return DXGI_FORMAT_R8_UNORM;
    case DataHub::TextureReadFormat::RG8_UNorm:            return DXGI_FORMAT_R8G8_UNORM;
    case DataHub::TextureReadFormat::RGBA8_UNorm:          return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DataHub::TextureReadFormat::RGBA8_SRGB:           return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    case DataHub::TextureReadFormat::BGRA8_UNorm:          return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DataHub::TextureReadFormat::BGRA8_SRGB:           return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    case DataHub::TextureReadFormat::R10G10B10A2_UNorm:    return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DataHub::TextureReadFormat::R11G11B10_Float:      return DXGI_FORMAT_R11G11B10_FLOAT;
    case DataHub::TextureReadFormat::R16_Float:            return DXGI_FORMAT_R16_FLOAT;
    case DataHub::TextureReadFormat::RG16_Float:           return DXGI_FORMAT_R16G16_FLOAT;
    case DataHub::TextureReadFormat::RGBA16_Float:         return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case DataHub::TextureReadFormat::R32_Float:            return DXGI_FORMAT_R32_FLOAT;
    case DataHub::TextureReadFormat::RG32_Float:           return DXGI_FORMAT_R32G32_FLOAT;
    case DataHub::TextureReadFormat::RGBA32_Float:         return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case DataHub::TextureReadFormat::R16_UNorm:            return DXGI_FORMAT_R16_UNORM;
    case DataHub::TextureReadFormat::RG16_UNorm:           return DXGI_FORMAT_R16G16_UNORM;
    case DataHub::TextureReadFormat::RGBA16_UNorm:         return DXGI_FORMAT_R16G16B16A16_UNORM;
    case DataHub::TextureReadFormat::RG8_SNorm:            return DXGI_FORMAT_R8G8_SNORM;
    case DataHub::TextureReadFormat::RGBA8_SNorm:          return DXGI_FORMAT_R8G8B8A8_SNORM;
    case DataHub::TextureReadFormat::RG16_SNorm:           return DXGI_FORMAT_R16G16_SNORM;
    case DataHub::TextureReadFormat::R8_UInt:              return DXGI_FORMAT_R8_UINT;
    case DataHub::TextureReadFormat::R16_UInt:             return DXGI_FORMAT_R16_UINT;
    case DataHub::TextureReadFormat::R32_UInt:             return DXGI_FORMAT_R32_UINT;
    case DataHub::TextureReadFormat::RGB9E5_SharedExp:     return DXGI_FORMAT_R9G9B9E5_SHAREDEXP;

    case DataHub::TextureReadFormat::BC1_UNorm:            return DXGI_FORMAT_BC1_UNORM;
    case DataHub::TextureReadFormat::BC1_SRGB:             return DXGI_FORMAT_BC1_UNORM_SRGB;
    case DataHub::TextureReadFormat::BC2_UNorm:            return DXGI_FORMAT_BC2_UNORM;
    case DataHub::TextureReadFormat::BC2_SRGB:             return DXGI_FORMAT_BC2_UNORM_SRGB;
    case DataHub::TextureReadFormat::BC3_UNorm:            return DXGI_FORMAT_BC3_UNORM;
    case DataHub::TextureReadFormat::BC3_SRGB:             return DXGI_FORMAT_BC3_UNORM_SRGB;
    case DataHub::TextureReadFormat::BC4_UNorm:            return DXGI_FORMAT_BC4_UNORM;
    case DataHub::TextureReadFormat::BC4_SNorm:            return DXGI_FORMAT_BC4_SNORM;
    case DataHub::TextureReadFormat::BC5_UNorm:            return DXGI_FORMAT_BC5_UNORM;
    case DataHub::TextureReadFormat::BC5_SNorm:            return DXGI_FORMAT_BC5_SNORM;
    case DataHub::TextureReadFormat::BC6H_UF16:            return DXGI_FORMAT_BC6H_UF16;
    case DataHub::TextureReadFormat::BC6H_SF16:            return DXGI_FORMAT_BC6H_SF16;
    case DataHub::TextureReadFormat::BC7_UNorm:            return DXGI_FORMAT_BC7_UNORM;
    case DataHub::TextureReadFormat::BC7_SRGB:             return DXGI_FORMAT_BC7_UNORM_SRGB;

    case DataHub::TextureReadFormat::D16_UNorm:            return DXGI_FORMAT_D16_UNORM;
    case DataHub::TextureReadFormat::D24_UNorm_S8_UInt:    return DXGI_FORMAT_D24_UNORM_S8_UINT;
    case DataHub::TextureReadFormat::D32_Float:            return DXGI_FORMAT_D32_FLOAT;
    case DataHub::TextureReadFormat::D32_Float_S8X24_UInt: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;

    default:                                  				return DXGI_FORMAT_UNKNOWN;
    }
}

static DXGI_FORMAT GetDSFormat(DataHub::TextureReadFormat f)
{
	switch (f)
	{
        case DataHub::TextureReadFormat::D16_UNorm:            return DXGI_FORMAT_R16_TYPELESS;
        case DataHub::TextureReadFormat::D24_UNorm_S8_UInt:    return DXGI_FORMAT_R24G8_TYPELESS;
        case DataHub::TextureReadFormat::D32_Float:            return DXGI_FORMAT_R32_TYPELESS;
        case DataHub::TextureReadFormat::D32_Float_S8X24_UInt: return DXGI_FORMAT_R32G8X24_TYPELESS;
        default:                                  				return DXGI_FORMAT_UNKNOWN;
	}
}

static bool SetLinkedMeshVertex(const DX12_Buffer& buffer, const DX12_BufferView& bufferView, DX12_Mesh& mesh, DX12_MeshView& view)
{
	using namespace DataHub;

	switch (buffer.stride)
	{
	case sizeof(VertexSimple):	mesh.vertexType = VertexType_Simple;	break;
	case sizeof(VertexStatic):	mesh.vertexType = VertexType_Static;	break;
	case sizeof(VertexSkinned):	mesh.vertexType = VertexType_Skinned;	break;
	default:					return false;
	}

	mesh.vertexCount = buffer.count;

	view.VBV.BufferLocation = bufferView.address;
	view.VBV.StrideInBytes = buffer.stride;
	view.VBV.SizeInBytes = buffer.stride * buffer.count;

	return true;
}

#pragma endregion



#pragma region ResourceControl

#pragma region InitResource

bool D3D12Renderer::InitResource()
{
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();


	#pragma region Sampler
	
	D3D12_STATIC_SAMPLER_DESC samplers[7] = {};

	for (UINT s = 0; s < _countof(samplers); s++)
	{
		samplers[s].MipLODBias = 0;
		samplers[s].MaxAnisotropy = 0;
		samplers[s].MinLOD = 0.0f;
		samplers[s].MaxLOD = D3D12_FLOAT32_MAX;
		samplers[s].ShaderRegister = s;
		samplers[s].RegisterSpace = 0;
		samplers[s].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
		samplers[s].BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK;
		samplers[s].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	}

	samplers[0].Filter = D3D12_FILTER_ANISOTROPIC;
	samplers[0].MaxAnisotropy = 16;
	samplers[0].AddressU = samplers[0].AddressV = samplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;

	samplers[1].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	samplers[1].AddressU = samplers[1].AddressV = samplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;

	samplers[2].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
	samplers[2].AddressU = samplers[2].AddressV = samplers[2].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;

	samplers[3].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	samplers[3].AddressU = samplers[3].AddressV = samplers[3].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;

	samplers[4].Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
	samplers[4].AddressU = samplers[4].AddressV = samplers[4].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;

	samplers[5].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	samplers[5].AddressU = samplers[5].AddressV = samplers[5].AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
	samplers[5].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	samplers[5].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;

	samplers[6].Filter = D3D12_FILTER_ANISOTROPIC;
	samplers[6].MaxAnisotropy = 16;
	samplers[6].AddressU = samplers[6].AddressV = samplers[6].AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;

	#pragma endregion


	
	#pragma region CreateRootSig

	D3D12_FEATURE_DATA_ROOT_SIGNATURE featureData = {};

	featureData.HighestVersion = D3D_ROOT_SIGNATURE_VERSION_1_1;

	if (FAILED(device->CheckFeatureSupport(D3D12_FEATURE_ROOT_SIGNATURE, &featureData, sizeof(featureData))))
	{
		featureData.HighestVersion = D3D_ROOT_SIGNATURE_VERSION_1_0;
	}


	// --- 칸 다뚫어놓는 디폴트 시그니처 (그래픽스 공용, 인덱스는 DX12_RootParam) ---
	// t space0 : 선행 출력 인스턴트 t0~t8 (RT 8 + DS), 1칸 테이블 x 9 -> 9개 하나씩 바인딩 (STex)
	// t space1 : CTex / STex (언바운드)	t space3 : 물체 칸의 구조버퍼 t0~t4 (루트 SRV, 칸 k 가 컴퓨트 버퍼 / 구조버퍼 타입이면 bk 대신 tk)	t space4 : 레이어 전역 텍스처 (큐브 t0 스페큘러 환경맵 / t1 디퓨즈 환경맵, 2D t2 전역 섀도우맵 / t3 로컬 섀도우맵 / t4 BRDF LUT / t5 자율칸, 3D t6 자율칸 / t7 자율칸, 1칸 테이블씩) + t8 그림자 프리셋 구조버퍼 / t9 자율 구조버퍼 (루트 SRV)
	// b space0 : 레이어 고정칸 (b0 카메라, b1 조명, b4 루트상수, b5 뷰포트)
	// b space1 : 레이어 데이터		b space2 : 액션 데이터		b space3 : 물체 칸 b0~b4 (= DRAWREQ_DATABOX_MAX)
	CD3DX12_ROOT_PARAMETER1 defaultRenderRootParams[RootParam_Count];

	for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
		defaultRenderRootParams[RootParam_ObjectCB0 + k].InitAsConstantBufferView(k, 3U);

	CD3DX12_DESCRIPTOR_RANGE1 loadedTextureRange;
	loadedTextureRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, UINT_MAX, 0, 1U,
		D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
	defaultRenderRootParams[RootParam_CTexTable].InitAsDescriptorTable(1, &loadedTextureRange, D3D12_SHADER_VISIBILITY_PIXEL);

	for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
		defaultRenderRootParams[RootParam_ObjectSB0 + k].InitAsShaderResourceView(k, 3U);

	CD3DX12_DESCRIPTOR_RANGE1 instantTextureRanges[INSTANT_SLOT_MAX];
	for (UINT s = 0; s < INSTANT_SLOT_MAX; s++)
	{
		instantTextureRanges[s].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, s, 0U,
			D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
		defaultRenderRootParams[RootParam_InstantSR0 + s].InitAsDescriptorTable(1, &instantTextureRanges[s], D3D12_SHADER_VISIBILITY_PIXEL);
	}

	defaultRenderRootParams[RootParam_ActionCB].InitAsConstantBufferView(0, 2U);
	defaultRenderRootParams[RootParam_LayerDataCB].InitAsConstantBufferView(0, 1U);
	defaultRenderRootParams[RootParam_ConditionCB].InitAsConstantBufferView(0, 0U);
	defaultRenderRootParams[RootParam_LightCB].InitAsConstantBufferView(1, 0U);

	CD3DX12_DESCRIPTOR_RANGE1 layerTextureRanges[LAYER_TEX_SLOT_MAX];
	for (UINT s = 0; s < LAYER_TEX_SLOT_MAX; s++)
	{
		layerTextureRanges[s].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, LAYER_TEX_SLOT_INFOS[s].shaderRegister, 4U,
			D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
		defaultRenderRootParams[RootParam_LayerTex0 + s].InitAsDescriptorTable(1, &layerTextureRanges[s], D3D12_SHADER_VISIBILITY_PIXEL);
	}

	defaultRenderRootParams[RootParam_ShadowPresetSB].InitAsShaderResourceView(8, 4U, D3D12_ROOT_DESCRIPTOR_FLAG_NONE, D3D12_SHADER_VISIBILITY_PIXEL);
	defaultRenderRootParams[RootParam_LayerCustomSB].InitAsShaderResourceView(9, 4U);

	defaultRenderRootParams[RootParam_Constants].InitAsConstants(4, 4, 0U, D3D12_SHADER_VISIBILITY_PIXEL);
	defaultRenderRootParams[RootParam_Viewports].InitAsConstants(8, 5, 0U);


	D3D12_ROOT_SIGNATURE_FLAGS defaultRenderRootSigFlags =
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT |
		D3D12_ROOT_SIGNATURE_FLAG_DENY_HULL_SHADER_ROOT_ACCESS |
		D3D12_ROOT_SIGNATURE_FLAG_DENY_DOMAIN_SHADER_ROOT_ACCESS |
		D3D12_ROOT_SIGNATURE_FLAG_DENY_GEOMETRY_SHADER_ROOT_ACCESS;



	CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC defaultRenderRootSigDesc;
	defaultRenderRootSigDesc.Init_1_1(
		_countof(defaultRenderRootParams),
		defaultRenderRootParams,
		_countof(samplers),
		samplers,
		defaultRenderRootSigFlags
	);


	ComPtr<ID3DBlob> rootSigRaw;
	ComPtr<ID3DBlob> error;


	if (FAILED(D3DX12SerializeVersionedRootSignature(&defaultRenderRootSigDesc, featureData.HighestVersion, &rootSigRaw, &error))
		|| FAILED(device->CreateRootSignature(0, rootSigRaw->GetBufferPointer(), rootSigRaw->GetBufferSize(), IID_PPV_ARGS(&defaultRenderRootSig))))
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 그래픽스 루트 시그니처 생성 실패");
		return false;
	}


	// --- 컴퓨트 루트 시그니처 (인덱스는 DX12_RootParamCompute) ---
	// t space0 : 읽기 버퍼 t0~t3 (루트 SRV)		u space0 : 쓰기 버퍼 u0~u3 (루트 UAV)
	// t space1 : 읽기 텍스처 t0~t3 (1칸 테이블)	u space1 : 쓰기 텍스처 u0~u3 (1칸 테이블)
	// t space2 : 선행 출력 인스턴트 t0~t8 (1칸 테이블 x 9)
	// b space0 : 카메라 등 b0 / 조명 b1	b space1 : 레이어 데이터 b0	b space2 : 액션 데이터 b0	(그래픽스와 같은 자리)
	// t space4 : 그림자 프리셋 구조버퍼 t8 / 자율 구조버퍼 t9 (루트 SRV, 그래픽스와 같은 자리). 섀도우맵 텍스처는 읽기 텍스처 칸으로 직접 넘길 것
	// t space3 : 구조버퍼 타입 액션 데이터 t0 (루트 SRV)
	CD3DX12_ROOT_PARAMETER1 computeRootParams[RootParamCS_Count];

	for (UINT k = 0; k < COMPUTE_BINDING_MAX; k++)
	{
		computeRootParams[RootParamCS_ReadBuffer0 + k].InitAsShaderResourceView(k, 0U);
		computeRootParams[RootParamCS_WriteBuffer0 + k].InitAsUnorderedAccessView(k, 0U);
	}

	CD3DX12_DESCRIPTOR_RANGE1 computeReadTexRanges[COMPUTE_BINDING_MAX];
	CD3DX12_DESCRIPTOR_RANGE1 computeWriteTexRanges[COMPUTE_BINDING_MAX];
	for (UINT k = 0; k < COMPUTE_BINDING_MAX; k++)
	{
		computeReadTexRanges[k].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, k, 1U,
			D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
		computeRootParams[RootParamCS_ReadTex0 + k].InitAsDescriptorTable(1, &computeReadTexRanges[k]);

		computeWriteTexRanges[k].Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, k, 1U,
			D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
		computeRootParams[RootParamCS_WriteTex0 + k].InitAsDescriptorTable(1, &computeWriteTexRanges[k]);
	}

	CD3DX12_DESCRIPTOR_RANGE1 computeInstantRanges[INSTANT_SLOT_MAX];
	for (UINT s = 0; s < INSTANT_SLOT_MAX; s++)
	{
		computeInstantRanges[s].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, s, 2U,
			D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE);
		computeRootParams[RootParamCS_InstantSR0 + s].InitAsDescriptorTable(1, &computeInstantRanges[s]);
	}

	computeRootParams[RootParamCS_ActionCB].InitAsConstantBufferView(0, 2U);
	computeRootParams[RootParamCS_LayerDataCB].InitAsConstantBufferView(0, 1U);
	computeRootParams[RootParamCS_ConditionCB].InitAsConstantBufferView(0, 0U);
	computeRootParams[RootParamCS_LightCB].InitAsConstantBufferView(1, 0U);
	computeRootParams[RootParamCS_ShadowPresetSB].InitAsShaderResourceView(8, 4U);
	computeRootParams[RootParamCS_LayerCustomSB].InitAsShaderResourceView(9, 4U);
	computeRootParams[RootParamCS_ActionSB].InitAsShaderResourceView(0, 3U);

	for (UINT k = 0; k < DRAWREQ_DATABOX_MAX; k++)
		computeRootParams[RootParamCS_ExtCB0 + k].InitAsConstantBufferView(k, 3U);

	D3D12_STATIC_SAMPLER_DESC computeSamplers[_countof(samplers)];
	for (UINT s = 0; s < _countof(samplers); s++)
	{
		computeSamplers[s] = samplers[s];
		computeSamplers[s].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	}


	CD3DX12_VERSIONED_ROOT_SIGNATURE_DESC computeRootSigDesc;
	computeRootSigDesc.Init_1_1(
		_countof(computeRootParams),
		computeRootParams,
		_countof(computeSamplers),
		computeSamplers,
		D3D12_ROOT_SIGNATURE_FLAG_NONE
	);

	rootSigRaw.Reset();
	error.Reset();

	if (FAILED(D3DX12SerializeVersionedRootSignature(&computeRootSigDesc, featureData.HighestVersion, &rootSigRaw, &error))
		|| FAILED(device->CreateRootSignature(0, rootSigRaw->GetBufferPointer(), rootSigRaw->GetBufferSize(), IID_PPV_ARGS(&computeRootSig))))
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 컴퓨트 루트 시그니처 생성 실패");
		return false;
	}

	#pragma endregion



	#pragma region InitGraphicResource

	if (!InitGraphicResource())
	{
		DebugReport(DataHub::RenderReport_Init, L"[Init] 기본 리소스 (쿼드 / 예약 텍스처 / 더미 버퍼 / 기본 셰이더) 준비 실패");
		return false;
	}

	PreUploadResource();

	#pragma endregion


	
	#pragma region InitCBArea

	cbArea_Light.clear();
	cbArea_Light.resize(FRAME_COUNT);
	cbArea_ShadowPreset.clear();
	cbArea_ShadowPreset.resize(FRAME_COUNT);

	for (size_t i = 0; i < FRAME_COUNT; i++)
	{
		cbArea_Condition[i] = std::make_unique<CBAreaAllocator<DataHub::RenderCondition>>(CB_AREA_SIZE_CONDITION);

		if (!cbArea_Light[i].Init((UINT)(RENDER_LIGHT_MAX * sizeof(DataHub::DataBox_RenderLight)), RENDER_LAYER_MAX, 0, 0))
			DebugReport(DataHub::RenderReport_Init, L"[CBArea] 조명 cbArea 생성 실패");
		if (!cbArea_ShadowPreset[i].Init((UINT)(RENDER_SHADOW_PRESET_MAX * sizeof(DataHub::DataBox_RenderShadowPreset)), RENDER_LAYER_MAX, 0, 0))
			DebugReport(DataHub::RenderReport_Init, L"[CBArea] 그림자 프리셋 cbArea 생성 실패");

		const uint32_t providerCount = DataHub::DataBoxCustomizer::GetProviderCount();

		cbArea_DataBox[i].clear();
		cbArea_DataBox[i].resize(providerCount);

		for (uint32_t tid = 0; tid < providerCount; tid++)
		{
			DataHub::IDtBProvider* provider = DataHub::DataBoxCustomizer::GetProvider(tid);
			if (provider == nullptr)
				continue;
			if (provider->uploadMode == DataHub::DataBoxUploadMode_None)
				continue;

			const bool ok = cbArea_DataBox[i][tid].Init((UINT)provider->sizeofType, CB_AREA_INIT_SIZE_DEFAULT, CB_AREA_SHRINK_FREQ, CB_AREA_SHRINK_THRESHOLD);
			if (!ok)
				DebugReport(DataHub::RenderReport_Init, L"[CBArea] 데이터박스 타입 cbArea 생성 실패 (stride 256 배수 아님 / 할당 실패)");
		}
	}

	dataSlotLUTList.resize(DataHub::DataBoxCustomizer::GetProviderCount());
	dataSlotStampList.resize(DataHub::DataBoxCustomizer::GetProviderCount());

	dataStructuredList.assign(DataHub::DataBoxCustomizer::GetProviderCount(), 0);
	for (uint32_t tid = 0; tid < DataHub::DataBoxCustomizer::GetProviderCount(); tid++)
	{
		DataHub::IDtBProvider* provider = DataHub::DataBoxCustomizer::GetProvider(tid);
		if (provider != nullptr && provider->uploadMode == DataHub::DataBoxUploadMode_Structured)
			dataStructuredList[tid] = 1;
	}

	#pragma endregion


	return true;

}


bool D3D12Renderer::InitShaderCompiler()
{
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const D3D_SHADER_MODEL candidates[] = {
		D3D_SHADER_MODEL_6_6, D3D_SHADER_MODEL_6_5, D3D_SHADER_MODEL_6_4,
		D3D_SHADER_MODEL_6_3, D3D_SHADER_MODEL_6_2, D3D_SHADER_MODEL_6_1, D3D_SHADER_MODEL_6_0 };

	bool found = false;
	for (size_t i = 0; i < _countof(candidates); i++)
	{
		D3D12_FEATURE_DATA_SHADER_MODEL data = { candidates[i] };
		if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &data, sizeof(data))))
		{
			shaderModel = data.HighestShaderModel;
			found = true;
			break;
		}
	}

	if (!found || shaderModel < D3D_SHADER_MODEL_6_0)
	{
		DebugReport(DataHub::RenderReport_Init, L"[Shader] 셰이더 모델 6.0 미지원 디바이스");
		return false;
	}
	if (shaderModel > D3D_SHADER_MODEL_6_6)
		shaderModel = D3D_SHADER_MODEL_6_6;


	HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils));
	if (SUCCEEDED(hr))
		hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler));
	if (SUCCEEDED(hr))
		hr = dxcUtils->CreateDefaultIncludeHandler(&dxcIncludeHandler);

	if (FAILED(hr))
	{
		DebugReport(DataHub::RenderReport_Init, L"[Shader] DXC 생성 실패 (dxcompiler.dll 확인)");
		return false;
	}

	return true;
}

bool D3D12Renderer::InitGraphicResource()
{
	using namespace DataHub;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const CD3DX12_RANGE readRange(0, 0);

	vector<ComPtr<ID3D12Resource>> uploadBufferList;
	uploadBufferList.reserve((DEFAULT_RES_MESH_COUNT - 1) * 2 + DEFAULT_RES_TEX_COUNT);


	BeginUploadCommands();

	
	#pragma region DefaultMesh

	csRefList_Mesh.assign(DEFAULT_RES_MESH_COUNT, 0);
	meshRefList_Dynamic.assign(DEFAULT_RES_MESH_COUNT, DYNAMIC_UPLOAD_NONE);

	meshList.emplace_back();
	meshViewList.emplace_back();
	meshViewList.back().subMeshes.push_back(DX12_SubMesh{ 0, 0, 0 });


	const VertexSimple quadVertices[4] = {
		{ DirectX::XMFLOAT3(-1.0f, -1.0f, 0.0f) },
		{ DirectX::XMFLOAT3(-1.0f,  1.0f, 0.0f) },
		{ DirectX::XMFLOAT3( 1.0f,  1.0f, 0.0f) },
		{ DirectX::XMFLOAT3( 1.0f, -1.0f, 0.0f) },
	};

	const VIndex quadIndices[6] = { 0, 1, 2, 0, 2, 3 };

	DX12_Mesh quad = {};
	quad.vertexType = VertexType_Simple;
	quad.vertexCount = 4;
	quad.indexCount = 6;

	DX12_MeshView quadView = {};

	auto vbDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(quadVertices));
	auto ibDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(quadIndices));


	ComPtr<ID3D12Resource> uploadQuadVB;
	ComPtr<ID3D12Resource> uploadQuadIB;

	if (FAILED(device->CreateCommittedResource(&DEFAULT_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &vbDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&quad.VB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&UPLOAD_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &vbDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadQuadVB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&DEFAULT_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &ibDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&quad.IB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&UPLOAD_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &ibDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadQuadIB))))
		return false;


	UINT8* pQuadData = nullptr;
	uploadQuadVB->Map(0, &readRange, (void**)&pQuadData);
	memcpy(pQuadData, quadVertices, sizeof(quadVertices));
	uploadQuadVB->Unmap(0, nullptr);

	uploadQuadIB->Map(0, &readRange, (void**)&pQuadData);
	memcpy(pQuadData, quadIndices, sizeof(quadIndices));
	uploadQuadIB->Unmap(0, nullptr);

	renderCMDList_Master->CopyBufferRegion(quad.VB.Get(), 0, uploadQuadVB.Get(), 0, sizeof(quadVertices));
	renderCMDList_Master->CopyBufferRegion(quad.IB.Get(), 0, uploadQuadIB.Get(), 0, sizeof(quadIndices));


	D3D12_RESOURCE_BARRIER quadBarriers[2] = {
		CD3DX12_RESOURCE_BARRIER::Transition(quad.VB.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER),
		CD3DX12_RESOURCE_BARRIER::Transition(quad.IB.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER),
	};

	renderCMDList_Master->ResourceBarrier(2, quadBarriers);
	

	quadView.VBV.BufferLocation = quad.VB->GetGPUVirtualAddress();
	quadView.VBV.StrideInBytes = sizeof(VertexSimple);
	quadView.VBV.SizeInBytes = sizeof(quadVertices);

	quadView.IBV.BufferLocation = quad.IB->GetGPUVirtualAddress();
	quadView.IBV.Format = MESH_INDEX_FORMAT;
	quadView.IBV.SizeInBytes = sizeof(quadIndices);

	quadView.subMeshes.push_back(DX12_SubMesh{ 0, 6, 0 });
	

	meshList.emplace_back(std::move(quad));
	meshViewList.emplace_back(std::move(quadView));

	uploadBufferList.push_back(std::move(uploadQuadVB));
	uploadBufferList.push_back(std::move(uploadQuadIB));


	VertexStatic boxVertices[8] = {};
	for (int i = 0; i < 8; i++)
	{
		boxVertices[i].Pos = DirectX::XMFLOAT3((i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f, (i & 4) ? 0.5f : -0.5f);
		boxVertices[i].Normal = DirectX::XMFLOAT3(0.0f, 1.0f, 0.0f);
		boxVertices[i].Tangent = DirectX::XMFLOAT3(1.0f, 0.0f, 0.0f);
		boxVertices[i].Color = DirectX::XMFLOAT4(1.0f, 1.0f, 1.0f, 1.0f);
	}

	const VIndex boxIndices[24] = {
		0, 1,  2, 3,  4, 5,  6, 7,
		0, 2,  1, 3,  4, 6,  5, 7,
		0, 4,  1, 5,  2, 6,  3, 7,
	};

	DX12_Mesh box = {};
	box.vertexType = VertexType_Static;
	box.vertexCount = 8;
	box.indexCount = 24;

	DX12_MeshView boxView = {};

	auto boxVBDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(boxVertices));
	auto boxIBDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(boxIndices));


	ComPtr<ID3D12Resource> uploadBoxVB;
	ComPtr<ID3D12Resource> uploadBoxIB;

	if (FAILED(device->CreateCommittedResource(&DEFAULT_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &boxVBDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&box.VB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&UPLOAD_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &boxVBDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBoxVB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&DEFAULT_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &boxIBDesc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&box.IB))))
		return false;
	if (FAILED(device->CreateCommittedResource(&UPLOAD_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &boxIBDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBoxIB))))
		return false;


	UINT8* pBoxData = nullptr;
	uploadBoxVB->Map(0, &readRange, (void**)&pBoxData);
	memcpy(pBoxData, boxVertices, sizeof(boxVertices));
	uploadBoxVB->Unmap(0, nullptr);

	uploadBoxIB->Map(0, &readRange, (void**)&pBoxData);
	memcpy(pBoxData, boxIndices, sizeof(boxIndices));
	uploadBoxIB->Unmap(0, nullptr);

	renderCMDList_Master->CopyBufferRegion(box.VB.Get(), 0, uploadBoxVB.Get(), 0, sizeof(boxVertices));
	renderCMDList_Master->CopyBufferRegion(box.IB.Get(), 0, uploadBoxIB.Get(), 0, sizeof(boxIndices));


	D3D12_RESOURCE_BARRIER boxBarriers[2] = {
		CD3DX12_RESOURCE_BARRIER::Transition(box.VB.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER),
		CD3DX12_RESOURCE_BARRIER::Transition(box.IB.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER),
	};

	renderCMDList_Master->ResourceBarrier(2, boxBarriers);


	boxView.VBV.BufferLocation = box.VB->GetGPUVirtualAddress();
	boxView.VBV.StrideInBytes = sizeof(VertexStatic);
	boxView.VBV.SizeInBytes = sizeof(boxVertices);

	boxView.IBV.BufferLocation = box.IB->GetGPUVirtualAddress();
	boxView.IBV.Format = MESH_INDEX_FORMAT;
	boxView.IBV.SizeInBytes = sizeof(boxIndices);

	boxView.subMeshes.push_back(DX12_SubMesh{ 0, 24, 0 });


	meshList.emplace_back(std::move(box));
	meshViewList.emplace_back(std::move(boxView));

	uploadBufferList.push_back(std::move(uploadBoxVB));
	uploadBufferList.push_back(std::move(uploadBoxIB));
		
	#pragma endregion


	#pragma region DefaultTexture

	const uint32_t DefaultErrorRaw = 0xFFFF00FF;
	const uint32_t DefaultTransparentRaw = 0x00000000;
	const uint32_t None_DiffuseRaw = 0xFFFFFFFF;
	const uint32_t None_NormalRaw = 0xFFFF8080;
	const uint32_t None_ORMRaw = 0xFF0080FF;
	const uint32_t None_EmissionRaw = 0xFF000000;

	const int texWidth = sizeof(uint32_t);


	D3D12_SUBRESOURCE_DATA DefaultErrorData = {};
	DefaultErrorData.pData = &DefaultErrorRaw;
	DefaultErrorData.RowPitch = texWidth;
	DefaultErrorData.SlicePitch = DefaultErrorData.RowPitch;

	D3D12_SUBRESOURCE_DATA DefaultTransparentData = {};
	DefaultTransparentData.pData = &DefaultTransparentRaw;
	DefaultTransparentData.RowPitch = texWidth;
	DefaultTransparentData.SlicePitch = DefaultTransparentData.RowPitch;

	D3D12_SUBRESOURCE_DATA None_DiffuseData = {};
	None_DiffuseData.pData = &None_DiffuseRaw;
	None_DiffuseData.RowPitch = texWidth;
	None_DiffuseData.SlicePitch = None_DiffuseData.RowPitch;

	D3D12_SUBRESOURCE_DATA None_NormalData = {};
	None_NormalData.pData = &None_NormalRaw;
	None_NormalData.RowPitch = texWidth;
	None_NormalData.SlicePitch = None_NormalData.RowPitch;

	D3D12_SUBRESOURCE_DATA None_ORMData = {};
	None_ORMData.pData = &None_ORMRaw;
	None_ORMData.RowPitch = texWidth;
	None_ORMData.SlicePitch = None_ORMData.RowPitch;

	D3D12_SUBRESOURCE_DATA None_EmissionData = {};
	None_EmissionData.pData = &None_EmissionRaw;
	None_EmissionData.RowPitch = texWidth;
	None_EmissionData.SlicePitch = None_EmissionData.RowPitch;


	D3D12_RESOURCE_DESC textureDesc = {};
	textureDesc.MipLevels = 1;
	textureDesc.Width = 1;
	textureDesc.Height = 1;
	textureDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
	textureDesc.DepthOrArraySize = 1;
	textureDesc.SampleDesc.Count = 1;
	textureDesc.SampleDesc.Quality = 0;
	textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;



	ComPtr<ID3D12Resource> DefaultErrorTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&DefaultErrorTexture))))
		return false;
		

	const UINT64 uploadTextureSizeDefault = GetRequiredIntermediateSize(DefaultErrorTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTextureDefault;

	auto errUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSizeDefault);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&errUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTextureDefault))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), DefaultErrorTexture.Get(), uploadTextureDefault.Get(), 0, 0, 1, &DefaultErrorData);

	auto defaultResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		DefaultErrorTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &defaultResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(DefaultErrorTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTextureDefault));



	ComPtr<ID3D12Resource> TransparentTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&TransparentTexture))))
		return false;
		

	const UINT64 uploadTextureSizeTransparent = GetRequiredIntermediateSize(TransparentTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTextureTransparent;

	auto transparentUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSizeTransparent);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&transparentUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTextureTransparent))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), TransparentTexture.Get(), uploadTextureTransparent.Get(), 0, 0, 1, &DefaultTransparentData);

	auto transparentResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		TransparentTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &transparentResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(TransparentTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTextureTransparent));



	ComPtr<ID3D12Resource> None_DiffuseTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_DiffuseTexture))))
		return false;
		

	const UINT64 uploadTextureSize1 = GetRequiredIntermediateSize(None_DiffuseTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture1;

	auto diffUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize1);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&diffUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture1))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_DiffuseTexture.Get(), uploadTexture1.Get(), 0, 0, 1, &None_DiffuseData);

	auto diffResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_DiffuseTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &diffResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_DiffuseTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture1));



	ComPtr<ID3D12Resource> None_NormalTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_NormalTexture))))
		return false;
		

	const UINT64 uploadTextureSize2 = GetRequiredIntermediateSize(None_NormalTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture2;

	auto normUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize2);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&normUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture2))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_NormalTexture.Get(), uploadTexture2.Get(), 0, 0, 1, &None_NormalData);

	auto normResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_NormalTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &normResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_NormalTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture2));


	
	ComPtr<ID3D12Resource> None_ORMTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_ORMTexture))))
		return false;
		

	const UINT64 uploadTextureSize3 = GetRequiredIntermediateSize(None_ORMTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture3;

	auto ormUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize3);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&ormUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture3))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_ORMTexture.Get(), uploadTexture3.Get(), 0, 0, 1, &None_ORMData);

	auto ormResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_ORMTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
		;

	renderCMDList_Master->ResourceBarrier(1, &ormResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_ORMTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture3));


	
	ComPtr<ID3D12Resource> None_EmissionTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&textureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_EmissionTexture))))
		return false;
		

	const UINT64 uploadTextureSize4 = GetRequiredIntermediateSize(None_EmissionTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture4;

	auto emsUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize4);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&emsUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture4))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_EmissionTexture.Get(), uploadTexture4.Get(), 0, 0, 1, &None_EmissionData);

	auto emsResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_EmissionTexture.Get(), 
		D3D12_RESOURCE_STATE_COPY_DEST, 
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)
		;

	renderCMDList_Master->ResourceBarrier(1, &emsResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_EmissionTexture),
			1,
			1,
			textureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
            false
			
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture4));



	const float None_ShadowRaw = 1.0f;

	D3D12_SUBRESOURCE_DATA None_ShadowData = {};
	None_ShadowData.pData = &None_ShadowRaw;
	None_ShadowData.RowPitch = sizeof(float);
	None_ShadowData.SlicePitch = None_ShadowData.RowPitch;

	D3D12_RESOURCE_DESC shadowTextureDesc = textureDesc;
	shadowTextureDesc.Format = DXGI_FORMAT_R32_FLOAT;

	ComPtr<ID3D12Resource> None_ShadowTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&shadowTextureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_ShadowTexture))))
		return false;


	const UINT64 uploadTextureSize5 = GetRequiredIntermediateSize(None_ShadowTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture5;

	auto sdwUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize5);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&sdwUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture5))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_ShadowTexture.Get(), uploadTexture5.Get(), 0, 0, 1, &None_ShadowData);

	auto sdwResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_ShadowTexture.Get(),
		D3D12_RESOURCE_STATE_COPY_DEST,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &sdwResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_ShadowTexture),
			1,
			1,
			shadowTextureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
			false
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture5));



	const uint32_t None_CubeRaw = 0xFF000000;

	D3D12_SUBRESOURCE_DATA None_CubeDatas[6] = {};
	for (UINT f = 0; f < 6; f++)
	{
		None_CubeDatas[f].pData = &None_CubeRaw;
		None_CubeDatas[f].RowPitch = texWidth;
		None_CubeDatas[f].SlicePitch = None_CubeDatas[f].RowPitch;
	}

	D3D12_RESOURCE_DESC cubeTextureDesc = textureDesc;
	cubeTextureDesc.DepthOrArraySize = 6;

	ComPtr<ID3D12Resource> None_CubeTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&cubeTextureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_CubeTexture))))
		return false;


	const UINT64 uploadTextureSize6 = GetRequiredIntermediateSize(None_CubeTexture.Get(), 0, 6);
	ComPtr<ID3D12Resource> uploadTexture6;

	auto cubeUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize6);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&cubeUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture6))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_CubeTexture.Get(), uploadTexture6.Get(), 0, 0, 6, None_CubeDatas);

	auto cubeResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_CubeTexture.Get(),
		D3D12_RESOURCE_STATE_COPY_DEST,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &cubeResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_CubeTexture),
			6,
			1,
			cubeTextureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
			true
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture6));



	vector<uint16_t> Default_BRDFLutRaw((size_t)DEFAULT_BRDF_LUT_SIZE * DEFAULT_BRDF_LUT_SIZE * 2);

	for (UINT y = 0; y < DEFAULT_BRDF_LUT_SIZE; y++)
	{
		for (UINT x = 0; x < DEFAULT_BRDF_LUT_SIZE; x++)
		{
			float scale = 0.0f;
			float bias = 0.0f;
			IntegrateEnvBRDF(((float)x + 0.5f) / (float)DEFAULT_BRDF_LUT_SIZE, ((float)y + 0.5f) / (float)DEFAULT_BRDF_LUT_SIZE, scale, bias);

			const size_t texel = ((size_t)y * DEFAULT_BRDF_LUT_SIZE + x) * 2;
			Default_BRDFLutRaw[texel] = (uint16_t)(scale * 65535.0f + 0.5f);
			Default_BRDFLutRaw[texel + 1] = (uint16_t)(bias * 65535.0f + 0.5f);
		}
	}

	D3D12_SUBRESOURCE_DATA Default_BRDFLutData = {};
	Default_BRDFLutData.pData = Default_BRDFLutRaw.data();
	Default_BRDFLutData.RowPitch = (LONG_PTR)DEFAULT_BRDF_LUT_SIZE * 2 * sizeof(uint16_t);
	Default_BRDFLutData.SlicePitch = Default_BRDFLutData.RowPitch * DEFAULT_BRDF_LUT_SIZE;

	D3D12_RESOURCE_DESC lutTextureDesc = textureDesc;
	lutTextureDesc.Width = DEFAULT_BRDF_LUT_SIZE;
	lutTextureDesc.Height = DEFAULT_BRDF_LUT_SIZE;
	lutTextureDesc.Format = DXGI_FORMAT_R16G16_UNORM;

	ComPtr<ID3D12Resource> Default_BRDFLutTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&lutTextureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&Default_BRDFLutTexture))))
		return false;


	const UINT64 uploadTextureSize7 = GetRequiredIntermediateSize(Default_BRDFLutTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture7;

	auto lutUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize7);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&lutUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture7))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), Default_BRDFLutTexture.Get(), uploadTexture7.Get(), 0, 0, 1, &Default_BRDFLutData);

	auto lutResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		Default_BRDFLutTexture.Get(),
		D3D12_RESOURCE_STATE_COPY_DEST,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &lutResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(Default_BRDFLutTexture),
			1,
			1,
			lutTextureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE2D,
			false
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture7));


	const uint8_t None_VolumeRaw[4] = { 0, 0, 0, 255 };

	D3D12_SUBRESOURCE_DATA None_VolumeData = {};
	None_VolumeData.pData = None_VolumeRaw;
	None_VolumeData.RowPitch = sizeof(None_VolumeRaw);
	None_VolumeData.SlicePitch = None_VolumeData.RowPitch;

	D3D12_RESOURCE_DESC volumeTextureDesc = textureDesc;
	volumeTextureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D;
	volumeTextureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;

	ComPtr<ID3D12Resource> None_VolumeTexture;

	if (FAILED(device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&volumeTextureDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&None_VolumeTexture))))
		return false;


	const UINT64 uploadTextureSize8 = GetRequiredIntermediateSize(None_VolumeTexture.Get(), 0, 1);
	ComPtr<ID3D12Resource> uploadTexture8;

	auto volumeUploadResDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize8);

	if (FAILED(device->CreateCommittedResource(
		&UPLOAD_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&volumeUploadResDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&uploadTexture8))))
		return false;


	UpdateSubresources(renderCMDList_Master.Get(), None_VolumeTexture.Get(), uploadTexture8.Get(), 0, 0, 1, &None_VolumeData);

	auto volumeResBar = CD3DX12_RESOURCE_BARRIER::Transition(
		None_VolumeTexture.Get(),
		D3D12_RESOURCE_STATE_COPY_DEST,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
	);

	renderCMDList_Master->ResourceBarrier(1, &volumeResBar);

	textureList.emplace_back(
		DX12_Texture{
			std::move(None_VolumeTexture),
			1,
			1,
			volumeTextureDesc.Format,
			D3D12_RESOURCE_DIMENSION_TEXTURE3D,
			false
		}
	);

	uploadBufferList.push_back(std::move(uploadTexture8));


	texRefList_CTex.assign(DEFAULT_RES_TEX_COUNT, {});
	texRefMask_STex.assign(DEFAULT_RES_TEX_COUNT, false);
	singleTextureList.assign(DEFAULT_RES_TEX_COUNT, {});
	frameMarkList_STex.assign(DEFAULT_RES_TEX_COUNT, 0);
	texRefList_WTex.assign(DEFAULT_RES_TEX_COUNT, {});
	texRefList_Dynamic.assign(DEFAULT_RES_TEX_COUNT, DYNAMIC_UPLOAD_NONE);

	#pragma endregion


	#pragma region DefaultCSBuffer

	ComputeBuffer dummyDesc;
	dummyDesc.stride = CSBUFFER_DUMMY_STRIDE;
	dummyDesc.count = CSBUFFER_DUMMY_COUNT;

	DX12_Buffer dummy;
	DX12_BufferView dummyView;
	if (!CreateBufferResource(dummyDesc, dummy, dummyView, uploadBufferList))
		return false;

	csBufferList.emplace_back(std::move(dummy));
	csBufferViewList.push_back(dummyView);
	csBufferRefList_Dynamic.assign(DEFAULT_RES_CSBUFFER_COUNT, DYNAMIC_UPLOAD_NONE);

	#pragma endregion


	FlushUploadCommands();

	uploadBufferList.clear();


	#pragma region DefaultShader

	shaderList.clear();
	shaderList.resize(DEFAULT_RES_SHADER_COUNT);
	shaderList[DEFAULT_SHADER_COMPOSITE_PS] = std::make_pair(defaultShaderDir + L"/defaultComposite_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_SKYBOX_VS] = std::make_pair(defaultShaderDir + L"/defaultSkyBox_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_SKYBOX_PS] = std::make_pair(defaultShaderDir + L"/defaultSkyBox_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_BG_PS] = std::make_pair(defaultShaderDir + L"/defaultBG_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_WORLD_VS] = std::make_pair(defaultShaderDir + L"/defaultWorld_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_WORLD_OPQ_PS] = std::make_pair(defaultShaderDir + L"/defaultWorldOPQ_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_WORLD_TP_PS] = std::make_pair(defaultShaderDir + L"/defaultWorldTP_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_PARTICLE_VS] = std::make_pair(defaultShaderDir + L"/defaultParticle_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_PARTICLE_PS] = std::make_pair(defaultShaderDir + L"/defaultParticle_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_PARTICLE_DUST_PS] = std::make_pair(defaultShaderDir + L"/defaultParticleDust_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_SHADOW_VS] = std::make_pair(defaultShaderDir + L"/defaultShadow_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_PP_VS] = std::make_pair(defaultShaderDir + L"/defaultPP_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_SSAO_PS] = std::make_pair(defaultShaderDir + L"/defaultSSAO_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_AOBLUR_PS] = std::make_pair(defaultShaderDir + L"/defaultAOBlur_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_DEFERRED_LIGHTING_PS] = std::make_pair(defaultShaderDir + L"/defaultDeferredLighting_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_BLOOM_PREFILTER_PS] = std::make_pair(defaultShaderDir + L"/defaultBloomPrefilter_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_BLOOM_DOWN_PS] = std::make_pair(defaultShaderDir + L"/defaultBloomDown_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_BLOOM_UP_PS] = std::make_pair(defaultShaderDir + L"/defaultBloomUp_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_BLOOM_COMBINE_PS] = std::make_pair(defaultShaderDir + L"/defaultBloomCombine_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_TONEMAP_PS] = std::make_pair(defaultShaderDir + L"/defaultTonemap_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_FXAA_PS] = std::make_pair(defaultShaderDir + L"/defaultFXAA_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_SKINNING_CS] = std::make_pair(defaultShaderDir + L"/defaultSkinning_CS.hlsl", ShaderType_CS);
	shaderList[DEFAULT_SHADER_PARTICLE_CS] = std::make_pair(defaultShaderDir + L"/defaultParticle_CS.hlsl", ShaderType_CS);
	shaderList[DEFAULT_SHADER_PARTICLE_BURST_CS] = std::make_pair(defaultShaderDir + L"/defaultParticleBurst_CS.hlsl", ShaderType_CS);
	shaderList[DEFAULT_SHADER_PICK_PS] = std::make_pair(defaultShaderDir + L"/defaultPick_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_DEBUG_PS] = std::make_pair(defaultShaderDir + L"/defaultDebug_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_DEBUG_HIGHLIGHT_PS] = std::make_pair(defaultShaderDir + L"/defaultDebugHighlight_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_FOG_PS] = std::make_pair(defaultShaderDir + L"/defaultFog_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_FOG_LIGHT_CS] = std::make_pair(defaultShaderDir + L"/defaultFogLight_CS.hlsl", ShaderType_CS);
	shaderList[DEFAULT_SHADER_FOG_INTEGRATE_CS] = std::make_pair(defaultShaderDir + L"/defaultFogIntegrate_CS.hlsl", ShaderType_CS);
	shaderList[DEFAULT_SHADER_SCREEN_QUAD_VS] = std::make_pair(defaultShaderDir + L"/defaultScreenQuad_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_SCREEN_PS] = std::make_pair(defaultShaderDir + L"/defaultScreen_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_SCREEN_MESH_VS] = std::make_pair(defaultShaderDir + L"/defaultScreenMesh_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_SCREEN_INSTANCED_VS] = std::make_pair(defaultShaderDir + L"/defaultScreenInstanced_VS.hlsl", ShaderType_VS);
	shaderList[DEFAULT_SHADER_FINISH_PS] = std::make_pair(defaultShaderDir + L"/defaultFinish_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_LENS_PS] = std::make_pair(defaultShaderDir + L"/defaultLens_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_DOF_PS] = std::make_pair(defaultShaderDir + L"/defaultDoF_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_GODRAY_PS] = std::make_pair(defaultShaderDir + L"/defaultGodray_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_FXAA_QUALITY_PS] = std::make_pair(defaultShaderDir + L"/defaultFXAAQuality_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_SHARPEN_PS] = std::make_pair(defaultShaderDir + L"/defaultSharpen_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_RADIAL_BLUR_PS] = std::make_pair(defaultShaderDir + L"/defaultRadialBlur_PS.hlsl", ShaderType_PS);
	shaderList[DEFAULT_SHADER_GLITCH_PS] = std::make_pair(defaultShaderDir + L"/defaultGlitch_PS.hlsl", ShaderType_PS);


	ComPtr<IDxcBlob> defaultPP_VSRaw;
	ComPtr<IDxcBlob> defaultComposite_PSRaw;

	if (!CompileShader(DEFAULT_SHADER_PP_VS, SHADER_VARIANT_NONE, defaultPP_VSRaw))
		return false;
	if (!CompileShader(DEFAULT_SHADER_COMPOSITE_PS, SHADER_VARIANT_NONE, defaultComposite_PSRaw))
		return false;


	if (drawPropIdLUT.size() < DEFAULT_RES_PSOBODY_COUNT)
		DebugReport(RenderReport_Init, L"[Init] 허브 빌트인 drawProp 이 없음 (DataHub::Init 순서 확인)");

	psoGeneratorList.resize(DEFAULT_RES_PSOBODY_COUNT);

	DrawProp& sky = psoGeneratorList[RESERVED_DRAWPROP_SKYBOX_ID].psoBody;
	sky.depthUsage = DrawProp_DepthUsage_Background;	sky.cullType = DrawProp_CullType_None;	sky.blendType = DrawProp_BlendType_None;
	sky.vertexType = VertexType_Simple;					sky.VSId = DEFAULT_SHADER_SKYBOX_VS;	sky.PSId = DEFAULT_SHADER_SKYBOX_PS;

	DrawProp& bg = psoGeneratorList[RESERVED_DRAWPROP_BG_ID].psoBody;
	bg.depthUsage = DrawProp_DepthUsage_Background;		bg.cullType = DrawProp_CullType_None;	bg.blendType = DrawProp_BlendType_None;
	bg.vertexType = VertexType_Simple;					bg.VSId = DEFAULT_SHADER_PP_VS;	bg.PSId = DEFAULT_SHADER_BG_PS;

	DrawProp& opq = psoGeneratorList[RESERVED_DRAWPROP_OPAQUE_ID].psoBody;
	opq.depthUsage = DrawProp_DepthUsage_Opaque;		opq.cullType = DrawProp_CullType_Back;	opq.blendType = DrawProp_BlendType_None;
	opq.vertexType = VertexType_Static;					opq.VSId = DEFAULT_SHADER_WORLD_VS;	opq.PSId = DEFAULT_SHADER_WORLD_OPQ_PS;

	DrawProp& opqSkin = psoGeneratorList[RESERVED_DRAWPROP_OPAQUE_SKINNED_ID].psoBody;
	opqSkin = opq;	opqSkin.vertexType = VertexType_Skinned;

	DrawProp& opqClip = psoGeneratorList[RESERVED_DRAWPROP_OPAQUE_CLIP_ID].psoBody;
	opqClip = opq;	opqClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& opqSkinClip = psoGeneratorList[RESERVED_DRAWPROP_OPAQUE_SKINNED_CLIP_ID].psoBody;
	opqSkinClip = opqSkin;	opqSkinClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& tp = psoGeneratorList[RESERVED_DRAWPROP_TRANSLUCENT_ID].psoBody;
	tp.depthUsage = DrawProp_DepthUsage_Translucent;	tp.cullType = DrawProp_CullType_Back;	tp.blendType = DrawProp_BlendType_Alpha;
	tp.vertexType = VertexType_Static;					tp.VSId = DEFAULT_SHADER_WORLD_VS;	tp.PSId = DEFAULT_SHADER_WORLD_TP_PS;

	DrawProp& tpSkin = psoGeneratorList[RESERVED_DRAWPROP_TRANSLUCENT_SKINNED_ID].psoBody;
	tpSkin = tp;	tpSkin.vertexType = VertexType_Skinned;

	DrawProp& particle = psoGeneratorList[RESERVED_DRAWPROP_PARTICLE_ID].psoBody;
	particle.depthUsage = DrawProp_DepthUsage_Translucent;	particle.cullType = DrawProp_CullType_None;	particle.blendType = DrawProp_BlendType_Addtive;
	particle.vertexType = VertexType_Simple;				particle.VSId = DEFAULT_SHADER_PARTICLE_VS;	particle.PSId = DEFAULT_SHADER_PARTICLE_PS;

	DrawProp& particleDust = psoGeneratorList[RESERVED_DRAWPROP_PARTICLE_DUST_ID].psoBody;
	particleDust = particle;	particleDust.PSId = DEFAULT_SHADER_PARTICLE_DUST_PS;

	DrawProp& sdw = psoGeneratorList[RESERVED_DRAWPROP_SHADOW_ID].psoBody;
	sdw.depthUsage = DrawProp_DepthUsage_Opaque;		sdw.cullType = DrawProp_CullType_Back;	sdw.blendType = DrawProp_BlendType_None;
	sdw.vertexType = VertexType_Static;					sdw.VSId = DEFAULT_SHADER_SHADOW_VS;	sdw.PSId = 0;
	sdw.depthBias = DrawProp_DepthBias_ShadowCaster;

	DrawProp& sdwSkin = psoGeneratorList[RESERVED_DRAWPROP_SHADOW_SKINNED_ID].psoBody;
	sdwSkin = sdw;	sdwSkin.vertexType = VertexType_Skinned;

	DrawProp& sdwClip = psoGeneratorList[RESERVED_DRAWPROP_SHADOW_CLIP_ID].psoBody;
	sdwClip = sdw;	sdwClip.blendType = DrawProp_BlendType_AlphaClip;	sdwClip.PSId = DEFAULT_SHADER_WORLD_OPQ_PS;

	DrawProp& sdwSkinClip = psoGeneratorList[RESERVED_DRAWPROP_SHADOW_SKINNED_CLIP_ID].psoBody;
	sdwSkinClip = sdwSkin;	sdwSkinClip.blendType = DrawProp_BlendType_AlphaClip;	sdwSkinClip.PSId = DEFAULT_SHADER_WORLD_OPQ_PS;

	DrawProp& ssao = psoGeneratorList[RESERVED_DRAWPROP_SSAO_ID].psoBody;
	ssao.depthUsage = DrawProp_DepthUsage_Screen;		ssao.cullType = DrawProp_CullType_None;	ssao.blendType = DrawProp_BlendType_None;
	ssao.vertexType = VertexType_Simple;				ssao.VSId = DEFAULT_SHADER_PP_VS;		ssao.PSId = DEFAULT_SHADER_SSAO_PS;

	DrawProp& aoBlur = psoGeneratorList[RESERVED_DRAWPROP_AOBLUR_ID].psoBody;
	aoBlur = ssao;	aoBlur.PSId = DEFAULT_SHADER_AOBLUR_PS;

	DrawProp& deferredLighting = psoGeneratorList[RESERVED_DRAWPROP_DEFERRED_LIGHTING_ID].psoBody;
	deferredLighting = ssao;	deferredLighting.PSId = DEFAULT_SHADER_DEFERRED_LIGHTING_PS;

	DrawProp& bloomPrefilter = psoGeneratorList[RESERVED_DRAWPROP_BLOOM_PREFILTER_ID].psoBody;
	bloomPrefilter = ssao;	bloomPrefilter.PSId = DEFAULT_SHADER_BLOOM_PREFILTER_PS;

	DrawProp& bloomDown = psoGeneratorList[RESERVED_DRAWPROP_BLOOM_DOWN_ID].psoBody;
	bloomDown = ssao;	bloomDown.PSId = DEFAULT_SHADER_BLOOM_DOWN_PS;

	DrawProp& bloomUp = psoGeneratorList[RESERVED_DRAWPROP_BLOOM_UP_ID].psoBody;
	bloomUp = ssao;	bloomUp.PSId = DEFAULT_SHADER_BLOOM_UP_PS;

	DrawProp& bloomCombine = psoGeneratorList[RESERVED_DRAWPROP_BLOOM_COMBINE_ID].psoBody;
	bloomCombine = ssao;	bloomCombine.PSId = DEFAULT_SHADER_BLOOM_COMBINE_PS;

	DrawProp& tonemap = psoGeneratorList[RESERVED_DRAWPROP_TONEMAP_ID].psoBody;
	tonemap = ssao;	tonemap.PSId = DEFAULT_SHADER_TONEMAP_PS;

	DrawProp& fxaa = psoGeneratorList[RESERVED_DRAWPROP_FXAA_ID].psoBody;
	fxaa = ssao;	fxaa.PSId = DEFAULT_SHADER_FXAA_PS;

	DrawProp& pick = psoGeneratorList[RESERVED_DRAWPROP_PICK_ID].psoBody;
	pick.depthUsage = DrawProp_DepthUsage_Opaque;		pick.cullType = DrawProp_CullType_Back;	pick.blendType = DrawProp_BlendType_None;
	pick.vertexType = VertexType_Static;				pick.VSId = DEFAULT_SHADER_WORLD_VS;	pick.PSId = DEFAULT_SHADER_PICK_PS;

	DrawProp& pickSkin = psoGeneratorList[RESERVED_DRAWPROP_PICK_SKINNED_ID].psoBody;
	pickSkin = pick;	pickSkin.vertexType = VertexType_Skinned;

	DrawProp& pickClip = psoGeneratorList[RESERVED_DRAWPROP_PICK_CLIP_ID].psoBody;
	pickClip = pick;	pickClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& pickSkinClip = psoGeneratorList[RESERVED_DRAWPROP_PICK_SKINNED_CLIP_ID].psoBody;
	pickSkinClip = pickSkin;	pickSkinClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& debugLine = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_LINE_ID].psoBody;
	debugLine.depthUsage = DrawProp_DepthUsage_Background;	debugLine.cullType = DrawProp_CullType_None;	debugLine.blendType = DrawProp_BlendType_None;
	debugLine.vertexType = VertexType_Static;				debugLine.VSId = DEFAULT_SHADER_WORLD_VS;	debugLine.PSId = DEFAULT_SHADER_DEBUG_PS;
	debugLine.topology = DrawProp_Topology_LineList;

	DrawProp& debugWire = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_WIRE_ID].psoBody;
	debugWire = debugLine;	debugWire.topology = DrawProp_Topology_TriangleList;	debugWire.fillType = DrawProp_FillType_Wireframe;	debugWire.depthBias = DrawProp_DepthBias_Decal;

	DrawProp& debugWireSkin = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_WIRE_SKINNED_ID].psoBody;
	debugWireSkin = debugWire;	debugWireSkin.vertexType = VertexType_Skinned;

	DrawProp& debugFill = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_FILL_ID].psoBody;
	debugFill = debugLine;	debugFill.topology = DrawProp_Topology_TriangleList;

	DrawProp& debugFillSkin = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_ID].psoBody;
	debugFillSkin = debugFill;	debugFillSkin.vertexType = VertexType_Skinned;

	DrawProp& debugFillClip = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_FILL_CLIP_ID].psoBody;
	debugFillClip = debugFill;	debugFillClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& debugFillSkinClip = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_FILL_SKINNED_CLIP_ID].psoBody;
	debugFillSkinClip = debugFillSkin;	debugFillSkinClip.blendType = DrawProp_BlendType_AlphaClip;

	DrawProp& debugHighlight = psoGeneratorList[RESERVED_DRAWPROP_DEBUG_HIGHLIGHT_ID].psoBody;
	debugHighlight = ssao;	debugHighlight.PSId = DEFAULT_SHADER_DEBUG_HIGHLIGHT_PS;	debugHighlight.blendType = DrawProp_BlendType_Alpha;

	DrawProp& fog = psoGeneratorList[RESERVED_DRAWPROP_FOG_ID].psoBody;
	fog = ssao;	fog.PSId = DEFAULT_SHADER_FOG_PS;	fog.blendType = DrawProp_BlendType_Alpha;

	DrawProp& screen = psoGeneratorList[RESERVED_DRAWPROP_SCREEN_QUAD_ID].psoBody;
	screen.depthUsage = DrawProp_DepthUsage_Screen;		screen.cullType = DrawProp_CullType_None;	screen.blendType = DrawProp_BlendType_Alpha;
	screen.vertexType = VertexType_Simple;				screen.VSId = DEFAULT_SHADER_SCREEN_QUAD_VS;	screen.PSId = DEFAULT_SHADER_SCREEN_PS;

	DrawProp& screenMesh = psoGeneratorList[RESERVED_DRAWPROP_SCREEN_MESH_ID].psoBody;
	screenMesh = screen;	screenMesh.vertexType = VertexType_Static;	screenMesh.VSId = DEFAULT_SHADER_SCREEN_MESH_VS;

	DrawProp& screenInstanced = psoGeneratorList[RESERVED_DRAWPROP_SCREEN_INSTANCED_ID].psoBody;
	screenInstanced = screen;	screenInstanced.VSId = DEFAULT_SHADER_SCREEN_INSTANCED_VS;

	DrawProp& finish = psoGeneratorList[RESERVED_DRAWPROP_FINISH_ID].psoBody;
	finish = ssao;	finish.PSId = DEFAULT_SHADER_FINISH_PS;

	DrawProp& lens = psoGeneratorList[RESERVED_DRAWPROP_LENS_ID].psoBody;
	lens = ssao;	lens.PSId = DEFAULT_SHADER_LENS_PS;

	DrawProp& dof = psoGeneratorList[RESERVED_DRAWPROP_DOF_ID].psoBody;
	dof = ssao;	dof.PSId = DEFAULT_SHADER_DOF_PS;

	DrawProp& godray = psoGeneratorList[RESERVED_DRAWPROP_GODRAY_ID].psoBody;
	godray = ssao;	godray.PSId = DEFAULT_SHADER_GODRAY_PS;

	DrawProp& fxaaQuality = psoGeneratorList[RESERVED_DRAWPROP_FXAA_QUALITY_ID].psoBody;
	fxaaQuality = ssao;	fxaaQuality.PSId = DEFAULT_SHADER_FXAA_QUALITY_PS;

	DrawProp& sharpen = psoGeneratorList[RESERVED_DRAWPROP_SHARPEN_ID].psoBody;
	sharpen = ssao;	sharpen.PSId = DEFAULT_SHADER_SHARPEN_PS;

	DrawProp& radialBlur = psoGeneratorList[RESERVED_DRAWPROP_RADIAL_BLUR_ID].psoBody;
	radialBlur = ssao;	radialBlur.PSId = DEFAULT_SHADER_RADIAL_BLUR_PS;

	DrawProp& glitch = psoGeneratorList[RESERVED_DRAWPROP_GLITCH_ID].psoBody;
	glitch = ssao;	glitch.PSId = DEFAULT_SHADER_GLITCH_PS;

	#pragma endregion


	#pragma region DefaultPSO

	D3D12_GRAPHICS_PIPELINE_STATE_DESC compDesc = {};
	compDesc.pRootSignature = defaultRenderRootSig.Get();
	compDesc.VS = CD3DX12_SHADER_BYTECODE(defaultPP_VSRaw->GetBufferPointer(), defaultPP_VSRaw->GetBufferSize());
	compDesc.PS = CD3DX12_SHADER_BYTECODE(defaultComposite_PSRaw->GetBufferPointer(), defaultComposite_PSRaw->GetBufferSize());
	compDesc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	compDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	compDesc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	compDesc.DepthStencilState.DepthEnable = FALSE;
	compDesc.DepthStencilState.StencilEnable = FALSE;
	compDesc.SampleMask = UINT_MAX;
	compDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	compDesc.NumRenderTargets = 1;
	compDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	compDesc.DSVFormat = DXGI_FORMAT_UNKNOWN;
	compDesc.SampleDesc.Count = 1;

	HRESULT hr = device->CreateGraphicsPipelineState(&compDesc, IID_PPV_ARGS(&compositePSO));
	if (FAILED(hr))
	{
		DebugReport(RenderReport_Init, L"[Init] 레이어 합성 PSO 생성 실패");
		return false;
	}

	#pragma endregion


	#pragma region DefaultCombinedTexture

	ID3D12Resource* subresList[CTEX_COMBINED_SIZE] = {};
	D3D12_SHADER_RESOURCE_VIEW_DESC* srvDescList[CTEX_COMBINED_SIZE] = {};


	for (size_t i = 0; i < CTEX_COMBINED_SIZE; i++)
	{
		subresList[i] = textureList[0].Tex.Get();
	}
	

	UINT rvStartIndex;
	if (!rvHeap->SetCombinedSRV(subresList, srvDescList, CTEX_COMBINED_SIZE, rvStartIndex))
	{
		DebugReport(RenderReport_Init, L"[Init] 기본 CTex SRV 생성 실패");
		return false;
	}


	const CTexID id = combinedTextureList.size();

	DX12_CombinedTextureView CTex = { rvStartIndex };
	combinedTextureList.emplace_back(CTex);
	combinedTextureBodyList.emplace_back();

	#pragma endregion


	return true;

}

void D3D12Renderer::PreUploadResource()
{
	using namespace DataHub;

	vector<ComPtr<ID3D12Resource>> uploadBufferList;

	BeginUploadCommands();

	UploadMesh(uploadBufferList);
	UploadTexture(uploadBufferList);
	UploadCSBuffer(uploadBufferList);
	LinkCSBufferMesh(uploadBufferList);
	GetShaderInfo();

	BuildPSOBody();
	BuildCombinedTexture();

	FlushUploadCommands();


	flag_updateResources &= ~(uint32_t)RTBCMD_Upload;
}

#pragma endregion


#pragma region SketchCall

void D3D12Renderer::DetachReleaseResource()
{
	using namespace DataHub;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;

	if (flag_updateResources & RTBCMD_Release_Resource)
	{
		for (auto id : ReleaseMeshList)
		{
			if (id < meshList.size())
				DetachIdInLUT(meshIdLUT, id);
		}

		for (auto id : ReleaseCSBufferList)
		{
			if (id < csBufferList.size())
				DetachIdInLUT(csBufferIdLUT, id);
		}

		vector<bool> detachCTexIdMask(combinedTextureList.size(), false);

		for (auto id : ReleaseTextureList)
		{
			if (id >= textureList.size())
			{
				DebugReport(RenderReport_Contract, L"[Release] texId 범위 밖 (업로드 전 해제?), 무시");
				continue;
			}
			if (id < DEFAULT_RES_TEX_COUNT)
			{
				DebugReport(RenderReport_Contract, L"[Release] 예약 texId 해제 요청, 무시");
				continue;
			}

			DetachIdInLUT(textureIdLUT, id);

			auto& targetRefs_CTex = texRefList_CTex[id];
			for (auto [cTexId, slot] : targetRefs_CTex)
			{
				combinedTextureBodyList[cTexId].texId[slot] = 0;
				detachCTexIdMask[cTexId] = true;
			}
			targetRefs_CTex.clear();

			if (texRefMask_STex[id])
			{
				UINT rvIndex;

				if (rvHeap->SetSRV(textureList[0].Tex.Get(), nullptr, rvIndex))
				{
					retiredSTexViewLists[retireSlot].push_back(singleTextureList[id]);
					singleTextureList[id] = { rvIndex };
				}
				else
				{
					DebugReport(RenderReport_Limit, L"[STex] 디스크립터 힙 꽉참 (해제 예정 텍스처의 뷰는 제자리에서 에러 텍스처로)");
					rvHeap->UpdateSRV(singleTextureList[id].RVHeapIndex, textureList[0].Tex.Get(), nullptr);
				}
			}
		}

		for (size_t cTexId = 0; cTexId < detachCTexIdMask.size(); cTexId++)
		{
			if (!detachCTexIdMask[cTexId])
				continue;

			UINT rvStartIndex = combinedTextureList[0].RVHeapIndex;

			if (!BuildCombinedView(combinedTextureBodyList[cTexId], rvStartIndex))
				DebugReport(RenderReport_Limit, L"[CTex] 디스크립터 힙 꽉참 (해제 예정 텍스처를 쓰던 조합은 기본 texProp 뷰로)");

			if (combinedTextureList[cTexId].RVHeapIndex != combinedTextureList[0].RVHeapIndex)
				retiredCTexViewLists[retireSlot].push_back(combinedTextureList[cTexId]);
			combinedTextureList[cTexId] = { rvStartIndex };
		}
	}

	if (flag_updateResources & RTBCMD_Release_Prop)
	{
		for (auto id : ReleaseDrawPropList)
		{
			if (id < psoGeneratorList.size())
				DetachIdInLUT(drawPropIdLUT, id);
		}

		for (auto id : ReleaseTexPropList)
		{
			if (id < combinedTextureList.size())
				DetachIdInLUT(texPropIdLUT, id);
		}
	}
}

void D3D12Renderer::CollectManagedResource()
{
	for (size_t i = 0; i < texRefMask_STex.size(); i++)
	{
		if (!texRefMask_STex[i])
			continue;
		
		if ((currentFrameCount % UINT16_MAX) - frameMarkList_STex[i] > STEX_COLLECT_THRESHOLD)
		{
			rvHeap->UnSetSRV(singleTextureList[i].RVHeapIndex);
			singleTextureList[i].RVHeapIndex = 0;
			texRefMask_STex[i] = false;
		}
	}
}


void D3D12Renderer::ScheduledReleaseResource()
{
	using namespace DataHub;

	#if RENDER_DEBUG_CHECK
	const bool releasing = meshReleaseCount == 0 || texReleaseCount == 0 || csBufferReleaseCount == 0
		|| psoReleaseCount == 0 || cTexReleaseCount == 0;
	const bool pending = !uploadMeshList.empty() || !uploadTextureList.empty() || !uploadCSBufferList.empty()
		|| !linkCSBufferAsMeshList.empty() || !uploadDrawPropList.empty() || !uploadTexPropList.empty()
		|| !updateMeshList.empty() || !updateTextureList.empty() || !updateCSBufferList.empty()
		|| !updateDrawPropList.empty() || !updateTexPropList.empty()
		|| !updateDynamicMeshList.empty() || !updateDynamicTextureList.empty() || !updateDynamicCSBufferList.empty();

	if (releasing && pending)
		DebugReport(RenderReport_Contract, L"[Release] 해제 실행 시점에 허브 대기 리스트가 남아 있음 (Create / Update / Link 는 부른 프레임에 RTB 를 보내야 함)");
	#endif

	const bool loadFrozen = asyncLoadRunning
		|| !asyncLoadBatch_New.meshSrcList.empty() || !asyncLoadBatch_New.texSrcList.empty() || !asyncLoadBatch_New.csBufferSrcList.empty();

	if (!loadFrozen && meshReleaseCount > -1)
	{
		if (meshReleaseCount == 0)
			ReleaseMesh(releaseMeshIdMask);
		meshReleaseCount--;
	}
	if (!loadFrozen && texReleaseCount > -1)
	{
		if (texReleaseCount == 0)
			ReleaseTexture(releaseTexIdMask);
		texReleaseCount--;
	}
	if (!loadFrozen && csBufferReleaseCount > -1)
	{
		if (csBufferReleaseCount == 0)
			ReleaseCSBuffer(releaseCSBufferIdMask);
		csBufferReleaseCount--;
	}
	if (psoReleaseCount > -1)
	{
		if (psoReleaseCount == 0)
			ReleasePSOBody(releasePSOIdMask);
		psoReleaseCount--;
	}
	if (cTexReleaseCount > -1)
	{
		if (cTexReleaseCount == 0)
			ReleaseCombinedTexture(releaseCTexIdMask);
		cTexReleaseCount--;
	}
}


void D3D12Renderer::ReleaseRetiredResource()
{
	for (auto& view : retiredSTexViewLists[cpuFrameIndex])
		rvHeap->UnSetSRV(view.RVHeapIndex);

	for (auto& view : retiredCTexViewLists[cpuFrameIndex])
		rvHeap->UnSetSRV(view.RVHeapIndex, CTEX_COMBINED_SIZE);

	retiredSTexViewLists[cpuFrameIndex].clear();
	retiredCTexViewLists[cpuFrameIndex].clear();
	retiredMeshLists[cpuFrameIndex].clear();
	retiredTextureLists[cpuFrameIndex].clear();
	retiredCSBufferLists[cpuFrameIndex].clear();
	retiredPSOLists[cpuFrameIndex].clear();
	retiredDynamicLists[cpuFrameIndex].clear();
}

#pragma endregion


#pragma region UploadResource

void D3D12Renderer::UploadMesh(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	const size_t newMeshListSize = meshList.size() + uploadMeshList.size();
	meshList.reserve(newMeshListSize);
	meshViewList.reserve(newMeshListSize);
	releaseMeshIdMask.resize(newMeshListSize, false);
	csRefList_Mesh.resize(newMeshListSize, 0);
	meshRefList_Dynamic.resize(newMeshListSize, DYNAMIC_UPLOAD_NONE);
	meshLoadingMask.resize(newMeshListSize, false);


	if (uploadMeshList.empty())
		return;


	for (auto& upload : uploadMeshList)
	{
		if (upload.isAsync)
		{
			const size_t loadingId = meshList.size();
			const size_t subMeshCount = loadingId < meshSubMeshCountList.size() ? meshSubMeshCountList[loadingId] : 1;

			meshList.emplace_back();
			meshList.back().vertexType = upload.vertexType;
			meshViewList.emplace_back();
			meshViewList.back().subMeshes.resize(subMeshCount, DX12_SubMesh{ 0, 0, 0 });

			meshLoadingMask[loadingId] = true;
			asyncLoadBatch_New.meshSrcList.emplace_back((MeshID)loadingId, std::move(upload));
			continue;
		}

		DX12_Mesh mesh;
		DX12_MeshView view;

		if (!CreateMeshResource(upload, mesh, view, uploadBufferList))
		{
			bool linked = false;
			for (const auto& link : linkCSBufferAsMeshList)
				linked = linked || link.linkMeshId == meshList.size();

			if (!linked)
				DebugReport(DataHub::RenderReport_Contract, L"[Mesh] 업로드 항목 무효 (빈 데이터 / 생성 실패) -> 빈 메쉬로 자리만");

			const size_t rejectedId = meshList.size();
			const size_t subMeshCount = rejectedId < meshSubMeshCountList.size() ? meshSubMeshCountList[rejectedId] : 1;

			meshList.emplace_back();
			meshViewList.emplace_back();
			meshViewList.back().subMeshes.resize(subMeshCount, DX12_SubMesh{ 0, 0, 0 });
			continue;
		}

		meshList.emplace_back(std::move(mesh));
		meshViewList.emplace_back(std::move(view));
		BuildDynamicUpload(meshViewList.back(), upload.isDynamic, meshRefList_Dynamic[meshList.size() - 1]);
	}


	uploadMeshList.clear();
}

void D3D12Renderer::UploadTexture(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	const size_t newTextureListSize = textureList.size() + uploadTextureList.size();
	textureList.reserve(newTextureListSize);
	texRefMask_STex.resize(newTextureListSize, false);
	singleTextureList.resize(newTextureListSize, {});
	frameMarkList_STex.resize(newTextureListSize, 0);
	texRefList_WTex.resize(newTextureListSize, {});
	texRefList_Dynamic.resize(newTextureListSize, DYNAMIC_UPLOAD_NONE);

	releaseTexIdMask.resize(newTextureListSize, false);
	texLoadingMask.resize(newTextureListSize, false);

	if (uploadTextureList.empty())
		return;


	for (auto& upload : uploadTextureList)
	{
		if (upload.isAsync && upload.usage != TextureUsage_ReadOnly)
		{
			DebugReport(DataHub::RenderReport_Contract, L"[Tex] 쓰기 용도 텍스처는 비동기 로딩 불가 (동기로 처리)");
		}
		else if (upload.isAsync && !upload.subresources.empty())
		{
			const size_t loadingId = textureList.size();

			textureList.emplace_back(textureList[0]);

			texLoadingMask[loadingId] = true;
			asyncLoadBatch_New.texSrcList.emplace_back((TexID)loadingId, std::move(upload));
			continue;
		}

		DX12_Texture texture;

		if (!CreateTextureResource(upload, texture, uploadBufferList))
		{
			DebugReport(DataHub::RenderReport_Contract, L"[Tex] 텍스처 업로드 거부 (에러 텍스처로 자리만)");
			textureList.emplace_back(textureList[0]);
			continue;
		}

		textureList.emplace_back(std::move(texture));
		BuildWritableTexture(textureList.back(), upload, texRefList_WTex[textureList.size() - 1]);
		BuildDynamicUpload(textureList.back(), upload.isDynamic, texRefList_Dynamic[textureList.size() - 1]);
	}


	texRefList_CTex.resize(textureList.size(), {});


	uploadTextureList.clear();

}

void D3D12Renderer::UploadCSBuffer(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	const size_t newListSize = csBufferList.size() + uploadCSBufferList.size();
	csBufferLoadingMask.resize(newListSize, false);
	csBufferRefList_Dynamic.resize(newListSize, DYNAMIC_UPLOAD_NONE);

	if (uploadCSBufferList.empty())
		return;

	csBufferList.reserve(newListSize);
	csBufferViewList.reserve(newListSize);
	releaseCSBufferIdMask.resize(newListSize, false);


	for (auto& upload : uploadCSBufferList)
	{
		if (upload.isAsync && !upload.data.empty())
		{
			const size_t loadingId = csBufferList.size();

			csBufferList.push_back(csBufferList[0]);
			csBufferViewList.push_back(csBufferViewList[0]);

			csBufferLoadingMask[loadingId] = true;
			asyncLoadBatch_New.csBufferSrcList.emplace_back((CSBufferID)loadingId, std::move(upload));
			continue;
		}

		DX12_Buffer buffer;
		DX12_BufferView view;

		if (!CreateBufferResource(upload, buffer, view, uploadBufferList))
		{
			DebugReport(RenderReport_Contract, L"[CSBuffer] 업로드 항목 무효 (stride / count / data 크기) -> 더미로 자리만");
			csBufferList.push_back(csBufferList[0]);
			csBufferViewList.push_back(csBufferViewList[0]);
			continue;
		}

		csBufferList.emplace_back(std::move(buffer));
		csBufferViewList.push_back(view);
		BuildDynamicUpload(csBufferList.back(), upload.isDynamic, csBufferRefList_Dynamic[csBufferList.size() - 1]);
	}


	uploadCSBufferList.clear();
}

void D3D12Renderer::LinkCSBufferMesh(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	if (linkCSBufferAsMeshList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (auto& link : linkCSBufferAsMeshList)
	{
		const MeshID meshId = link.linkMeshId;
		const CSBufferID csBufferId = link.csBufferId;

		if (meshId >= meshList.size() || csBufferId == 0 || csBufferId >= csBufferList.size())
		{
			DebugReport(RenderReport_Contract, L"[Link] meshId / csBufferId 범위 밖 (업로드 전 링크?), 빈 메쉬 유지");
			continue;
		}

		if ((csBufferId < csBufferLoadingMask.size() && csBufferLoadingMask[csBufferId]) || (meshId < meshLoadingMask.size() && meshLoadingMask[meshId]))
		{
			DebugReport(RenderReport_Contract, L"[Link] 비동기 로딩 중인 컴퓨트 버퍼 / 메쉬에는 링크 불가, 무시");
			continue;
		}

		DX12_Mesh mesh;
		DX12_MeshView view;

		if (!SetLinkedMeshVertex(csBufferList[csBufferId], csBufferViewList[csBufferId], mesh, view))
		{
			DebugReport(RenderReport_Contract, L"[Link] 컴퓨트 버퍼 stride 가 정점 타입 (Simple / Static / Skinned) 과 안 맞음, 빈 메쉬 유지");
			continue;
		}

		if (!CreateIndexResource(link.indices, link.subMeshes, csBufferList[csBufferId].count, mesh, view, uploadBufferList))
		{
			DebugReport(RenderReport_Contract, L"[Link] 인덱스 비어 있음 / 생성 실패, 빈 메쉬 유지");
			continue;
		}

		retiredMeshLists[retireSlot].push_back(std::move(meshList[meshId]));
		meshList[meshId] = std::move(mesh);
		meshViewList[meshId] = std::move(view);
		meshSubMeshCountList[meshId] = (uint16_t)meshViewList[meshId].subMeshes.size();
		csRefList_Mesh[meshId] = csBufferId;
	}


	linkCSBufferAsMeshList.clear();
}


void D3D12Renderer::GetShaderInfo()
{
	using namespace DataHub;

	shaderList.insert(
		shaderList.end(),
		std::make_move_iterator(loadShaderList.begin()),
		std::make_move_iterator(loadShaderList.end())
	);

	loadShaderList = vector<ShaderInfo>();
}


void D3D12Renderer::BuildPSOBody()
{
	using namespace DataHub;

	const size_t newListSize = psoGeneratorList.size() + uploadDrawPropList.size();

	psoGeneratorList.reserve(newListSize);

	releasePSOIdMask.resize(newListSize, false);


	const ShaderID shaderCount = (ShaderID)shaderList.size();
	bool rejected = false;

	for (const DrawProp& prop : uploadDrawPropList)
	{
		DX12_PSOGenerator generator = {};
		generator.psoBody = prop;

		if (prop.VSId == 0 || prop.PSId == 0 || prop.VSId >= shaderCount || prop.PSId >= shaderCount)
		{
			generator.psoBody.VSId = 0;
			generator.psoBody.PSId = 0;
			rejected = true;
		}

		psoGeneratorList.emplace_back(std::move(generator));
	}

	if (rejected)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[PSO] 셰이더 id 잘못된 drawProp 있음 (빈 drawProp 으로 자리만)");

		renderFrames[cpuFrameIndex].frameInvalidated = true;
	}

	uploadDrawPropList.clear();
}


void D3D12Renderer::BuildPSOVariant(PSOID psoId, OutputSignatureID sigId)
{
	using namespace DataHub;

	if (sigId == OUTPUT_SIGNATURE_INVALID || sigId >= outputSigCount)
		return;

	
	if (psoId >= psoGeneratorList.size())
	{
		DebugReport(DataHub::RenderReport_Invariant, L"[PSO] psoId 범위 밖");
		return;
	}

	DX12_PSOGenerator& generator = psoGeneratorList[psoId];

	if (generator.psoVariants[sigId] != nullptr)
		return;


	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const PSOBody& body = generator.psoBody;
	const DX12_OutputSignatureDesc sig = UnpackOutputSignature(outputSigIds[sigId]);
	const array<bool, RENDER_TARGET_MAX>& blendable = outputSigBlendableMasks[sigId];
	const Action_OutputLayout layout = sig.outputLayout;


	#pragma region PSOBases

	const D3D12_INPUT_ELEMENT_DESC MeshInputElements[] =
	{
		{ "POSITION",     0, DXGI_FORMAT_R32G32B32_FLOAT,    0, (UINT)offsetof(VertexSimple, Pos),         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD",     0, DXGI_FORMAT_R32G32_FLOAT,       0, (UINT)offsetof(VertexStatic, UV),          D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",       0, DXGI_FORMAT_R32G32B32_FLOAT,    0, (UINT)offsetof(VertexStatic, Normal),      D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TANGENT",      0, DXGI_FORMAT_R32G32B32_FLOAT,    0, (UINT)offsetof(VertexStatic, Tangent),     D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR",        0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, (UINT)offsetof(VertexStatic, Color),       D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "BLENDINDICES", 0, DXGI_FORMAT_R16G16B16A16_UINT,  0, (UINT)offsetof(VertexSkinned, BoneIdx),    D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "BLENDWEIGHT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, (UINT)offsetof(VertexSkinned, BoneWeight), D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
	};

    const D3D12_RASTERIZER_DESC DefaultRasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);

    const D3D12_BLEND_DESC DefaultBlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

	const D3D12_RENDER_TARGET_BLEND_DESC AlphaBlendDesc =
	{
		1,
		0,
		D3D12_BLEND_SRC_ALPHA,
		D3D12_BLEND_INV_SRC_ALPHA,
		D3D12_BLEND_OP_ADD,
		D3D12_BLEND_ONE,
		D3D12_BLEND_INV_SRC_ALPHA,
		D3D12_BLEND_OP_ADD,
		D3D12_LOGIC_OP_NOOP,
		D3D12_COLOR_WRITE_ENABLE_ALL
	};
	const D3D12_RENDER_TARGET_BLEND_DESC AdditiveBlendDesc =
	{
		1,
		0,
		D3D12_BLEND_ONE,
		D3D12_BLEND_ONE,
		D3D12_BLEND_OP_ADD,
		D3D12_BLEND_ZERO,
		D3D12_BLEND_ONE,
		D3D12_BLEND_OP_ADD,
		D3D12_LOGIC_OP_NOOP,
		D3D12_COLOR_WRITE_ENABLE_ALL
	};
	const D3D12_RENDER_TARGET_BLEND_DESC MultiplyBlendDesc =
	{
		1,
		0,
		D3D12_BLEND_DEST_COLOR,
		D3D12_BLEND_ZERO,
		D3D12_BLEND_OP_ADD,
		D3D12_BLEND_ZERO,
		D3D12_BLEND_ONE,
		D3D12_BLEND_OP_ADD,
		D3D12_LOGIC_OP_NOOP,
		D3D12_COLOR_WRITE_ENABLE_ALL
	};

    const D3D12_DEPTH_STENCIL_DESC DefaultDepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);

	const D3D12_INPUT_LAYOUT_DESC SimpleMeshInputLayout  = { MeshInputElements, 1 };
	const D3D12_INPUT_LAYOUT_DESC StaticMeshInputLayout  = { MeshInputElements, 5 };
	const D3D12_INPUT_LAYOUT_DESC SkinnedMeshInputLayout = { MeshInputElements, 7 };

	#pragma endregion


	#pragma region Shader

	const ShaderID shaderCount = (ShaderID)shaderList.size();
	const bool alphaClip = (body.blendType == DrawProp_BlendType_AlphaClip);
	const bool needPS = (layout != OutputLayout_DepthOnly) || alphaClip;

	if (body.VSId == 0 || body.VSId >= shaderCount
		|| (needPS && (body.PSId == 0 || body.PSId >= shaderCount)))
	{
		DebugReport(DataHub::RenderReport_Contract, L"[PSO] 셰이더 id 잘못됨 (변형 생성 안함)");
		return;
	}

	IDxcBlob* VSRaw = GetCompiledShader(body.VSId, ShaderVariantVS(body.vertexType));
	if (VSRaw == nullptr)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[PSO] VS 컴파일 실패 (변형 생성 안함)");
		return;
	}

	IDxcBlob* PSRaw = nullptr;
	if (needPS)
	{
		PSRaw = GetCompiledShader(body.PSId, ShaderVariantPS(layout, alphaClip));
		if (PSRaw == nullptr)
		{
			DebugReport(DataHub::RenderReport_Contract, L"[PSO] PS 컴파일 / 레이아웃 검증 실패 (변형 생성 안함)");
			return;
		}
	}

	#pragma endregion


	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc = {};

	psoDesc.pRootSignature = defaultRenderRootSig.Get();
	psoDesc.SampleMask = UINT_MAX;
	psoDesc.SampleDesc.Count = sig.sampleCount == 0 ? 1 : sig.sampleCount;
	psoDesc.SampleDesc.Quality = 0;

	psoDesc.RasterizerState = DefaultRasterizerState;
	psoDesc.BlendState = DefaultBlendState;
	psoDesc.DepthStencilState = DefaultDepthStencilState;


	psoDesc.VS = CD3DX12_SHADER_BYTECODE(VSRaw->GetBufferPointer(), VSRaw->GetBufferSize());
	if (PSRaw != nullptr)
		psoDesc.PS = CD3DX12_SHADER_BYTECODE(PSRaw->GetBufferPointer(), PSRaw->GetBufferSize());
		

	switch (body.topology)
	{
	default:
	case DrawProp_Topology_TriangleList:
	case DrawProp_Topology_TriangleStrip:
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		break;
	case DrawProp_Topology_LineList:
	case DrawProp_Topology_LineStrip:
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
		break;
	case DrawProp_Topology_PointList:
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
		break;
	}

	#pragma region Signature

	UINT numRenderTargets = 0;

	for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
	{
		psoDesc.RTVFormats[r] = sig.rtFormats[r];

		if (sig.rtFormats[r] != DXGI_FORMAT_UNKNOWN)
			numRenderTargets = r + 1;
	}

	psoDesc.NumRenderTargets = numRenderTargets;
	psoDesc.DSVFormat = sig.dsFormat;


	psoDesc.BlendState.IndependentBlendEnable = numRenderTargets > 1;

	for (uint8_t r = 0; r < numRenderTargets; r++)
	{
		if (sig.rtFormats[r] == DXGI_FORMAT_UNKNOWN)
			continue;

		DrawProp_BlendType blend;

		switch (sig.rtBlendOpts[r])
		{
		default:
		case Action_Output_BlendOption_ByBlendType:
			blend = alphaClip ? DrawProp_BlendType_None : body.blendType;
			break;

		case Action_Output_BlendOption_ForceNone:
			blend = DrawProp_BlendType_None;
			break;

		case Action_Output_BlendOption_ForceAlpha:
			blend = DrawProp_BlendType_Alpha;
			break;

		case Action_Output_BlendOption_ForceAddtive:
			blend = DrawProp_BlendType_Addtive;
			break;

		case Action_Output_BlendOption_ForceMultiply:
			blend = DrawProp_BlendType_Multiply;
			break;
		}

		if (blend != DrawProp_BlendType_None && !blendable[r])
		{
			DebugReport(DataHub::RenderReport_Contract, L"[PSO] 블렌드 안되는 포맷 칸에 블렌드 요구 (None 으로 대체)");
			blend = DrawProp_BlendType_None;
		}

		switch (blend)
		{
		default:
		case DrawProp_BlendType_None:
			psoDesc.BlendState.RenderTarget[r] = DefaultBlendState.RenderTarget[0];
			break;

		case DrawProp_BlendType_Alpha:
			psoDesc.BlendState.RenderTarget[r] = AlphaBlendDesc;
			break;

		case DrawProp_BlendType_Addtive:
			psoDesc.BlendState.RenderTarget[r] = AdditiveBlendDesc;
			break;

		case DrawProp_BlendType_Multiply:
			psoDesc.BlendState.RenderTarget[r] = MultiplyBlendDesc;
			break;
		}
	}


	if (sig.dsFormat == DXGI_FORMAT_UNKNOWN)
	{
		psoDesc.DepthStencilState.DepthEnable = FALSE;
		psoDesc.DepthStencilState.StencilEnable = FALSE;
	}
	else
	{
		switch (body.depthUsage)
		{
		default:
		case DrawProp_DepthUsage_Opaque:
			psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
			break;

		case DrawProp_DepthUsage_Translucent:
			psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
			psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
			break;

		case DrawProp_DepthUsage_Screen:
			psoDesc.DepthStencilState.DepthEnable = FALSE;
			break;

		case DrawProp_DepthUsage_Background:
			psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
			psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
			break;

		case DrawProp_DepthUsage_Equal:
			psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_EQUAL;
			psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
			break;

		case DrawProp_DepthUsage_Always:
			psoDesc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
			break;
		}

		if (sig.dsOpt == Action_Output_DepthOption_ForceDepthRead)
			psoDesc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
	}

	#pragma endregion


	#pragma region Body

	switch (body.cullType)
	{
	default:
	case DrawProp_CullType_Back:
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_BACK;
		break;

	case DrawProp_CullType_Front:
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_FRONT;
		break;

	case DrawProp_CullType_None:
		psoDesc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
		break;
	}

	switch (body.fillType)
	{
	default:
	case DrawProp_FillType_Solid:
		psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
		break;

	case DrawProp_FillType_Wireframe:
		psoDesc.RasterizerState.FillMode = D3D12_FILL_MODE_WIREFRAME;
		break;
	}

	switch (body.depthBias)
	{
	default:
	case DrawProp_DepthBias_None:
		break;

	case DrawProp_DepthBias_ShadowCaster:
		psoDesc.RasterizerState.DepthBias = DEPTH_BIAS_SHADOWCASTER;
		psoDesc.RasterizerState.SlopeScaledDepthBias = DEPTH_BIAS_SLOPE_SHADOWCASTER;
		psoDesc.RasterizerState.DepthBiasClamp = DEPTH_BIAS_CLAMP_SHADOWCASTER;
		break;

	case DrawProp_DepthBias_Decal:
		psoDesc.RasterizerState.DepthBias = DEPTH_BIAS_DECAL;
		psoDesc.RasterizerState.SlopeScaledDepthBias = DEPTH_BIAS_SLOPE_DECAL;
		psoDesc.RasterizerState.DepthBiasClamp = DEPTH_BIAS_CLAMP_DECAL;
		break;
	}

	if (body.stecilOpt.useStencil)
		DebugReport(DataHub::RenderReport_Contract, L"[PSO] 스텐실 옵션 미구현 (무시)");

	switch (body.vertexType)
	{
	default:
	case VertexType_Static:
		psoDesc.InputLayout = StaticMeshInputLayout;
		break;

	case VertexType_Skinned:
		psoDesc.InputLayout = SkinnedMeshInputLayout;
		break;

	case VertexType_Simple:
		psoDesc.InputLayout = SimpleMeshInputLayout;
		break;
	}

	#pragma endregion


	HRESULT hr = device->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&generator.psoVariants[sigId]));

	if (FAILED(hr))
	{
		generator.psoVariants[sigId].Reset();
		DebugReport(DataHub::RenderReport_Contract, L"[PSO] 변형 생성 실패 (해당 드로우 스킵됨)");
	}
}

void D3D12Renderer::BuildCombinedTexture()
{
	using namespace DataHub;

	const size_t newListSize = combinedTextureList.size() + uploadTexPropList.size();

	combinedTextureList.reserve(newListSize);
	combinedTextureBodyList.reserve(newListSize);

	releaseCTexIdMask.resize(newListSize, false);


	const DX12_CombinedTextureView defaultView = combinedTextureList[0];
	bool heapFull = false;

	for (const TextureProp& prop : uploadTexPropList)
	{
		const CTexID id = (CTexID)combinedTextureList.size();

		UINT rvStartIndex;
		if (!BuildCombinedView(prop, rvStartIndex))
		{
			combinedTextureList.emplace_back(defaultView);
			combinedTextureBodyList.emplace_back();
			heapFull = true;
			continue;
		}

		combinedTextureList.emplace_back(DX12_CombinedTextureView{ rvStartIndex });
		combinedTextureBodyList.emplace_back(prop);

		for (size_t i = 0; i < CTEX_COMBINED_SIZE; i++)
		{
			if (prop.texId[i] >= DEFAULT_RES_TEX_COUNT && prop.texId[i] < texRefList_CTex.size())
				texRefList_CTex[prop.texId[i]].emplace_back(id, (uint8_t)i);
		}
	}

	if (heapFull)
		DebugReport(DataHub::RenderReport_Limit, L"[CTex] 디스크립터 힙 꽉참 (기본 texProp 뷰로 자리만)");

	uploadTexPropList.clear();
}

#pragma endregion


#pragma region UpdateResources

void D3D12Renderer::UpdateMesh(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	if (updateMeshList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (auto& update : updateMeshList)
	{
		const MeshID id = update.first;

		if (id >= meshList.size())
		{
			DebugReport(RenderReport_Contract, L"[Mesh] 업데이트 meshId 범위 밖 (업로드 전 업데이트?), 무시");
			continue;
		}

		if (csRefList_Mesh[id] != 0)
		{
			DebugReport(RenderReport_Contract, L"[Mesh] 링크 메쉬 (컴퓨트 버퍼 별칭) 는 업데이트 불가, 무시");
			continue;
		}

		if (id < meshLoadingMask.size() && meshLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Mesh] 비동기 로딩 중인 메쉬는 업데이트 불가, 무시");
			continue;
		}

		if (update.second.isAsync)
		{
			meshLoadingMask[id] = true;
			asyncLoadBatch_New.meshSrcList.emplace_back(id, std::move(update.second));
			continue;
		}

		DX12_Mesh mesh;
		DX12_MeshView view;

		if (!CreateMeshResource(update.second, mesh, view, uploadBufferList))
		{
			DebugReport(RenderReport_Contract, L"[Mesh] 업데이트 항목 무효 (빈 데이터 / 생성 실패), 기존 유지");
			continue;
		}

		retiredMeshLists[retireSlot].push_back(std::move(meshList[id]));
		meshList[id] = std::move(mesh);
		meshViewList[id] = std::move(view);
		meshSubMeshCountList[id] = (uint16_t)meshViewList[id].subMeshes.size();
		BuildDynamicUpload(meshViewList[id], update.second.isDynamic, meshRefList_Dynamic[id]);

		for (size_t p = 0; p < pendingDynamicMeshList.size(); p++)
		{
			if (pendingDynamicMeshList[p].first != id)
				continue;

			pendingDynamicMeshList.erase(pendingDynamicMeshList.begin() + p);
			break;
		}
	}


	updateMeshList.clear();
}

void D3D12Renderer::UpdateTexture(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	if (updateTextureList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (auto& update : updateTextureList)
	{
		const TexID id = update.first;

		if (id >= textureList.size())
		{
			DebugReport(RenderReport_Contract, L"[Tex] 업데이트 texId 범위 밖 (업로드 전 업데이트?), 무시");
			continue;
		}

		if (id < texLoadingMask.size() && texLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Tex] 비동기 로딩 중인 텍스처는 업데이트 불가, 무시");
			continue;
		}

		if (update.second.isAsync && update.second.usage != TextureUsage_ReadOnly)
		{
			DebugReport(RenderReport_Contract, L"[Tex] 쓰기 용도 텍스처는 비동기 로딩 불가 (동기로 처리)");
		}
		else if (update.second.isAsync && !update.second.subresources.empty())
		{
			texLoadingMask[id] = true;
			asyncLoadBatch_New.texSrcList.emplace_back(id, std::move(update.second));
			continue;
		}

		DX12_Texture texture;

		if (!CreateTextureResource(update.second, texture, uploadBufferList))
		{
			DebugReport(RenderReport_Contract, L"[Tex] 텍스처 업데이트 거부, 기존 유지");
			continue;
		}

		retiredTextureLists[retireSlot].push_back(std::move(textureList[id]));
		textureList[id] = std::move(texture);
		BuildWritableTexture(textureList[id], update.second, texRefList_WTex[id]);
		BuildDynamicUpload(textureList[id], update.second.isDynamic, texRefList_Dynamic[id]);

		for (size_t p = 0; p < pendingDynamicTextureList.size(); p++)
		{
			if (pendingDynamicTextureList[p].first != id)
				continue;

			pendingDynamicTextureList.erase(pendingDynamicTextureList.begin() + p);
			break;
		}

		if (texRefMask_STex[id])
		{
			retiredSTexViewLists[retireSlot].push_back(singleTextureList[id]);
			singleTextureList[id] = {};
			texRefMask_STex[id] = false;
		}

		for (auto& ref : texRefList_CTex[id])
		{
			const CTexID cTexId = ref.first;

			UINT rvStartIndex = combinedTextureList[0].RVHeapIndex;

			if (!BuildCombinedView(combinedTextureBodyList[cTexId], rvStartIndex))
				DebugReport(RenderReport_Limit, L"[CTex] 디스크립터 힙 꽉참 (업데이트된 텍스처의 조합은 기본 texProp 뷰로)");

			if (combinedTextureList[cTexId].RVHeapIndex != combinedTextureList[0].RVHeapIndex)
				retiredCTexViewLists[retireSlot].push_back(combinedTextureList[cTexId]);
			combinedTextureList[cTexId] = { rvStartIndex };
		}
	}


	updateTextureList.clear();
}

void D3D12Renderer::UpdateCSBuffer(vector<ComPtr<ID3D12Resource>>& uploadBufferList)
{
	using namespace DataHub;

	if (updateCSBufferList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (auto& update : updateCSBufferList)
	{
		const CSBufferID id = update.first;

		if (id >= csBufferList.size())
		{
			DebugReport(RenderReport_Contract, L"[CSBuffer] 업데이트 csBufferId 범위 밖 (업로드 전 업데이트?), 무시");
			continue;
		}

		if (id < csBufferLoadingMask.size() && csBufferLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[CSBuffer] 비동기 로딩 중인 컴퓨트 버퍼는 업데이트 불가, 무시");
			continue;
		}

		if (update.second.isAsync && !update.second.data.empty() && id < csBufferLoadingMask.size())
		{
			csBufferLoadingMask[id] = true;
			asyncLoadBatch_New.csBufferSrcList.emplace_back(id, std::move(update.second));
			continue;
		}

		DX12_Buffer buffer;
		DX12_BufferView view;

		if (!CreateBufferResource(update.second, buffer, view, uploadBufferList))
		{
			DebugReport(RenderReport_Contract, L"[CSBuffer] 업데이트 항목 무효 (stride / count / data 크기), 기존 유지");
			continue;
		}

		retiredCSBufferLists[retireSlot].push_back(std::move(csBufferList[id]));
		csBufferList[id] = std::move(buffer);
		csBufferViewList[id] = view;
		BuildDynamicUpload(csBufferList[id], update.second.isDynamic, csBufferRefList_Dynamic[id]);

		for (size_t p = 0; p < pendingDynamicCSBufferList.size(); p++)
		{
			if (pendingDynamicCSBufferList[p].first != id)
				continue;

			pendingDynamicCSBufferList.erase(pendingDynamicCSBufferList.begin() + p);
			break;
		}

		for (size_t m = 0; m < csRefList_Mesh.size(); m++)
		{
			if (csRefList_Mesh[m] != id)
				continue;

			if (!SetLinkedMeshVertex(csBufferList[id], view, meshList[m], meshViewList[m]))
			{
				DebugReport(RenderReport_Contract, L"[Link] 업데이트된 컴퓨트 버퍼 stride 가 정점 타입과 안 맞음 (링크 메쉬 -> 빈 메쉬)");
				UnlinkMesh((MeshID)m, retireSlot);
			}
		}
	}


	updateCSBufferList.clear();
}


void D3D12Renderer::UpdatePSOBody()
{
	using namespace DataHub;

	if (updateDrawPropList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	const ShaderID shaderCount = (ShaderID)shaderList.size();

	for (auto& update : updateDrawPropList)
	{
		const DrawPropID id = update.first;
		const DrawProp& prop = update.second;

		if (id >= psoGeneratorList.size())
		{
			DebugReport(RenderReport_Contract, L"[PSO] 업데이트 drawPropId 범위 밖 (빌드 전 업데이트?), 무시");
			continue;
		}

		if (prop.VSId == 0 || prop.PSId == 0 || prop.VSId >= shaderCount || prop.PSId >= shaderCount)
		{
			DebugReport(RenderReport_Contract, L"[PSO] 업데이트 drawProp 셰이더 id 잘못됨, 기존 유지");
			continue;
		}

		retiredPSOLists[retireSlot].push_back(std::move(psoGeneratorList[id]));
		psoGeneratorList[id] = {};
		psoGeneratorList[id].psoBody = prop;
	}

	updateDrawPropList.clear();
}

void D3D12Renderer::UpdateCombinedTexture()
{
	using namespace DataHub;

	if (updateTexPropList.empty())
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (auto& update : updateTexPropList)
	{
		const TexPropID id = update.first;
		const TextureProp& prop = update.second;

		if (id >= combinedTextureList.size())
		{
			DebugReport(RenderReport_Contract, L"[CTex] 업데이트 texPropId 범위 밖 (빌드 전 업데이트?), 무시");
			continue;
		}

		UINT rvStartIndex;
		if (!BuildCombinedView(prop, rvStartIndex))
		{
			DebugReport(RenderReport_Limit, L"[CTex] 디스크립터 힙 꽉참 (texProp 업데이트 무시)");
			continue;
		}

		if (combinedTextureList[id].RVHeapIndex != combinedTextureList[0].RVHeapIndex)
			retiredCTexViewLists[retireSlot].push_back(combinedTextureList[id]);
		combinedTextureList[id] = { rvStartIndex };

		RemoveCTexRef(texRefList_CTex, (CTexID)id);
		combinedTextureBodyList[id] = prop;

		for (size_t i = 0; i < CTEX_COMBINED_SIZE; i++)
		{
			if (prop.texId[i] >= DEFAULT_RES_TEX_COUNT && prop.texId[i] < texRefList_CTex.size())
				texRefList_CTex[prop.texId[i]].emplace_back((CTexID)id, (uint8_t)i);
		}
	}

	updateTexPropList.clear();
}

void D3D12Renderer::UpdateDynamicMesh()
{
	using namespace DataHub;

	if (updateDynamicMeshList.empty())
		return;


	for (auto& update : updateDynamicMeshList)
	{
		const MeshID id = update.first;
		const Mesh& src = update.second;

		if (id >= meshList.size() || meshRefList_Dynamic[id] == DYNAMIC_UPLOAD_NONE)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] meshId 범위 밖 / 동적 메쉬가 아님 (무시)");
			continue;
		}

		if (id < releaseMeshIdMask.size() && releaseMeshIdMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 해제 예정 메쉬 (무시)");
			continue;
		}

		if (id < meshLoadingMask.size() && meshLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 비동기 로딩 중인 메쉬 (무시)");
			continue;
		}

		size_t vertexCount = 0;

		switch (src.vertexType)
		{
		case VertexType_Simple:	vertexCount = src.verticesSimple.size();	break;
		case VertexType_Static:	vertexCount = src.verticesStatic.size();	break;
		case VertexType_Skinned:	vertexCount = src.verticesSkinned.size();	break;
		}

		const DX12_Mesh& mesh = meshList[id];

		if (src.vertexType != mesh.vertexType || vertexCount != mesh.vertexCount || (!src.indices.empty() && src.indices.size() != mesh.indexCount))
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 메쉬 모양이 다름 (정점 종류 / 정점 수 / 인덱스 수), 기존 유지");
			continue;
		}

		bool replaced = false;

		for (auto& pending : pendingDynamicMeshList)
		{
			if (pending.first != id)
				continue;

			if (update.second.indices.empty())
				update.second.indices = std::move(pending.second.indices);

			pending.second = std::move(update.second);
			replaced = true;
			break;
		}

		if (!replaced)
			pendingDynamicMeshList.emplace_back(std::move(update));
	}


	updateDynamicMeshList.clear();
}

void D3D12Renderer::UpdateDynamicTexture()
{
	using namespace DataHub;

	if (updateDynamicTextureList.empty())
		return;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();


	for (auto& update : updateDynamicTextureList)
	{
		const TexID id = update.first;
		const Texture& src = update.second;

		if (id >= textureList.size() || texRefList_Dynamic[id] == DYNAMIC_UPLOAD_NONE)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] texId 범위 밖 / 동적 텍스처가 아님 (무시)");
			continue;
		}

		if (id < releaseTexIdMask.size() && releaseTexIdMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 해제 예정 텍스처 (무시)");
			continue;
		}

		if (id < texLoadingMask.size() && texLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 비동기 로딩 중인 텍스처 (무시)");
			continue;
		}

		const D3D12_RESOURCE_DESC desc = textureList[id].Tex->GetDesc();
		const UINT subCount = dynamicUploadList[texRefList_Dynamic[id]].subCount;
		const uint32_t srcDepthOrArray = desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? src.data.depth : src.data.arraySize;

		if (ToDXGI(src.data.format) != desc.Format || src.data.width != desc.Width || src.data.height != desc.Height
			|| src.data.mipLevels != desc.MipLevels || srcDepthOrArray != desc.DepthOrArraySize || src.subresources.size() != subCount)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 텍스처 모양이 다름 (포맷 / 크기 / 밉 / 배열 수, 깊이 / 서브리소스 수), 기존 유지");
			continue;
		}

		bool inRange = true;

		for (UINT s = 0; s < subCount && inRange; s++)
		{
			D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
			UINT rowCount = 0;
			UINT64 rowSize = 0;
			device->GetCopyableFootprints(&desc, s, 1, 0, &footprint, &rowCount, &rowSize, nullptr);

			const SubresourceData& sub = src.subresources[s];
			const size_t lastSlice = (size_t)sub.slicePitch * (footprint.Footprint.Depth - 1);
			inRange = sub.rowPitch >= rowSize && sub.offset + lastSlice + (size_t)sub.rowPitch * (rowCount - 1) + (size_t)rowSize <= src.rawData.size();
		}

		if (!inRange)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 서브리소스가 rawData 범위 밖 / rowPitch 가 한 줄보다 작음, 기존 유지");
			continue;
		}

		bool replaced = false;

		for (auto& pending : pendingDynamicTextureList)
		{
			if (pending.first != id)
				continue;

			pending.second = std::move(update.second);
			replaced = true;
			break;
		}

		if (!replaced)
			pendingDynamicTextureList.emplace_back(std::move(update));
	}


	updateDynamicTextureList.clear();
}

void D3D12Renderer::UpdateDynamicCSBuffer()
{
	using namespace DataHub;

	if (updateDynamicCSBufferList.empty())
		return;


	for (auto& update : updateDynamicCSBufferList)
	{
		const CSBufferID id = update.first;
		const ComputeBuffer& src = update.second;

		if (id >= csBufferList.size() || csBufferRefList_Dynamic[id] == DYNAMIC_UPLOAD_NONE)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] csBufferId 범위 밖 / 동적 컴퓨트 버퍼가 아님 (무시)");
			continue;
		}

		if (id < releaseCSBufferIdMask.size() && releaseCSBufferIdMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 해제 예정 컴퓨트 버퍼 (무시)");
			continue;
		}

		if (id < csBufferLoadingMask.size() && csBufferLoadingMask[id])
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 비동기 로딩 중인 컴퓨트 버퍼 (무시)");
			continue;
		}

		const DX12_Buffer& buffer = csBufferList[id];

		if (src.stride != buffer.stride || src.count != buffer.count || src.data.size() != (size_t)buffer.stride * buffer.count)
		{
			DebugReport(RenderReport_Contract, L"[Dynamic] 컴퓨트 버퍼 모양이 다름 (stride / count / data 크기), 기존 유지");
			continue;
		}

		bool replaced = false;

		for (auto& pending : pendingDynamicCSBufferList)
		{
			if (pending.first != id)
				continue;

			pending.second = std::move(update.second);
			replaced = true;
			break;
		}

		if (!replaced)
			pendingDynamicCSBufferList.emplace_back(std::move(update));
	}


	updateDynamicCSBufferList.clear();
}

#pragma endregion


#pragma region AsyncLoad

void D3D12Renderer::AdoptAsyncLoad()
{
	using namespace DataHub;

	if (!asyncLoadRunning || !asyncLoadDone.load())
		return;

	DX12_AsyncLoadBatch& batch = asyncLoadBatch_Run;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	for (const RenderReport& report : batch.reportList)
		DebugReport(report.kind, report.msg);


	for (size_t i = 0; i < batch.meshSrcList.size(); i++)
	{
		const MeshID id = batch.meshSrcList[i].first;
		const bool failed = batch.meshList[i].VB == nullptr;

		meshLoadingMask[id] = false;

		STB_AsyncResourceResult result;
		result.id = (uint16_t)id;
		result.failed = failed;
		AsyncMeshResultList.push_back(result);

		if (failed)
			continue;

		asyncHomeBarrierList.emplace_back(batch.meshList[i].VB, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER);
		asyncHomeBarrierList.emplace_back(batch.meshList[i].IB, D3D12_RESOURCE_STATE_INDEX_BUFFER);

		retiredMeshLists[retireSlot].push_back(std::move(meshList[id]));
		meshList[id] = std::move(batch.meshList[i]);
		meshViewList[id] = std::move(batch.meshViewList[i]);
		meshSubMeshCountList[id] = (uint16_t)meshViewList[id].subMeshes.size();
		BuildDynamicUpload(meshViewList[id], batch.meshSrcList[i].second.isDynamic, meshRefList_Dynamic[id]);
	}


	for (size_t i = 0; i < batch.texSrcList.size(); i++)
	{
		const TexID id = batch.texSrcList[i].first;
		const bool failed = batch.textureList[i].Tex == nullptr;

		texLoadingMask[id] = false;

		STB_AsyncResourceResult result;
		result.id = (uint16_t)id;
		result.failed = failed;
		AsyncTextureResultList.push_back(result);

		if (failed)
			continue;

		asyncHomeBarrierList.emplace_back(batch.textureList[i].Tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

		retiredTextureLists[retireSlot].push_back(std::move(textureList[id]));
		textureList[id] = std::move(batch.textureList[i]);
		BuildWritableTexture(textureList[id], batch.texSrcList[i].second, texRefList_WTex[id]);
		BuildDynamicUpload(textureList[id], batch.texSrcList[i].second.isDynamic, texRefList_Dynamic[id]);

		if (texRefMask_STex[id])
		{
			retiredSTexViewLists[retireSlot].push_back(singleTextureList[id]);
			singleTextureList[id] = {};
			texRefMask_STex[id] = false;
		}

		for (auto& ref : texRefList_CTex[id])
		{
			const CTexID cTexId = ref.first;

			UINT rvStartIndex = combinedTextureList[0].RVHeapIndex;

			if (!BuildCombinedView(combinedTextureBodyList[cTexId], rvStartIndex))
				DebugReport(RenderReport_Limit, L"[CTex] 디스크립터 힙 꽉참 (비동기 로딩된 텍스처의 조합은 기본 texProp 뷰로)");

			if (combinedTextureList[cTexId].RVHeapIndex != combinedTextureList[0].RVHeapIndex)
				retiredCTexViewLists[retireSlot].push_back(combinedTextureList[cTexId]);
			combinedTextureList[cTexId] = { rvStartIndex };
		}
	}


	for (size_t i = 0; i < batch.csBufferSrcList.size(); i++)
	{
		const CSBufferID id = batch.csBufferSrcList[i].first;
		const bool failed = batch.csBufferList[i].Res == nullptr;

		csBufferLoadingMask[id] = false;

		STB_AsyncResourceResult result;
		result.id = (uint16_t)id;
		result.failed = failed;
		AsyncCSBufferResultList.push_back(result);

		if (failed)
			continue;

		asyncHomeBarrierList.emplace_back(batch.csBufferList[i].Res, CSBUFFER_HOME_STATE);

		retiredCSBufferLists[retireSlot].push_back(std::move(csBufferList[id]));
		csBufferList[id] = std::move(batch.csBufferList[i]);
		csBufferViewList[id] = batch.csBufferViewList[i];
		BuildDynamicUpload(csBufferList[id], batch.csBufferSrcList[i].second.isDynamic, csBufferRefList_Dynamic[id]);

		for (size_t m = 0; m < csRefList_Mesh.size(); m++)
		{
			if (csRefList_Mesh[m] != id)
				continue;

			if (!SetLinkedMeshVertex(csBufferList[id], csBufferViewList[id], meshList[m], meshViewList[m]))
			{
				DebugReport(RenderReport_Contract, L"[Link] 비동기 로딩된 컴퓨트 버퍼 stride 가 정점 타입과 안 맞음 (링크 메쉬 -> 빈 메쉬)");
				UnlinkMesh((MeshID)m, retireSlot);
			}
		}
	}


	asyncLoadBatch_Run = {};
	asyncLoadRunning = false;
}

void D3D12Renderer::SubmitAsyncLoad()
{
	if (asyncLoadRunning)
		return;

	if (asyncLoadBatch_New.meshSrcList.empty() && asyncLoadBatch_New.texSrcList.empty() && asyncLoadBatch_New.csBufferSrcList.empty())
		return;

	asyncLoadBatch_Run = std::move(asyncLoadBatch_New);
	asyncLoadBatch_New = {};

	asyncLoadRunning = true;
	asyncLoadDone.store(false);

	ThreadAllocator::getInstance().StartAsync([this]() { RunAsyncLoad(); });
}

void D3D12Renderer::RunAsyncLoad()
{
	DX12_AsyncLoadBatch& batch = asyncLoadBatch_Run;

	copyCMDAllocator->Reset();
	copyCMDList->Reset(copyCMDAllocator.Get(), nullptr);

	batch.meshList.resize(batch.meshSrcList.size());
	batch.meshViewList.resize(batch.meshSrcList.size());
	batch.textureList.resize(batch.texSrcList.size());
	batch.csBufferList.resize(batch.csBufferSrcList.size());
	batch.csBufferViewList.resize(batch.csBufferSrcList.size());


	for (size_t i = 0; i < batch.meshSrcList.size(); i++)
	{
		if (!CreateMeshResource(batch.meshSrcList[i].second, batch.meshList[i], batch.meshViewList[i], batch.uploadBufferList, &batch))
		{
			LoadReport(&batch, DataHub::RenderReport_Contract, L"[Mesh] 비동기 로딩 항목 무효 (빈 데이터 / 생성 실패)");
			batch.meshList[i] = {};
			batch.meshViewList[i] = {};
		}
	}

	for (size_t i = 0; i < batch.texSrcList.size(); i++)
	{
		if (!CreateTextureResource(batch.texSrcList[i].second, batch.textureList[i], batch.uploadBufferList, &batch))
		{
			LoadReport(&batch, DataHub::RenderReport_Contract, L"[Tex] 비동기 로딩 항목 무효 (생성 실패)");
			batch.textureList[i] = {};
		}
	}

	for (size_t i = 0; i < batch.csBufferSrcList.size(); i++)
	{
		if (!CreateBufferResource(batch.csBufferSrcList[i].second, batch.csBufferList[i], batch.csBufferViewList[i], batch.uploadBufferList, &batch))
		{
			LoadReport(&batch, DataHub::RenderReport_Contract, L"[CSBuffer] 비동기 로딩 항목 무효 (stride / count / 데이터 크기 / 생성 실패)");
			batch.csBufferList[i] = {};
			batch.csBufferViewList[i] = {};
		}
	}


	copyCMDList->Close();

	ID3D12CommandList* cmdLists[] = { copyCMDList.Get() };
	copyCMDQueue->ExecuteCommandLists(1, cmdLists);

	copyFenceValue++;
	copyCMDQueue->Signal(copyFence.Get(), copyFenceValue);

	if (copyFence->GetCompletedValue() < copyFenceValue)
	{
		copyFence->SetEventOnCompletion(copyFenceValue, copyFenceEvent);
		WaitForSingleObject(copyFenceEvent, INFINITE);
	}


	batch.uploadBufferList.clear();

	asyncLoadDone.store(true);
}

#pragma endregion


#pragma region ReleaseResource

void D3D12Renderer::ReleaseMesh(vector<bool>& releaseResIdMask)
{
	using namespace DataHub;
	

	releaseResIdMask.resize(meshList.size(), false);
	pendingDynamicMeshList.clear();

	uint16_t lastId = (uint16_t)meshList.size();

	for (uint16_t id = 0; id < releaseResIdMask.size(); id++)
	{
		if (!releaseResIdMask[id])
			continue;


		MeshID idUsable = meshList.size() - 1;

		while (idUsable > id && releaseResIdMask[idUsable])
			idUsable--;

		if (idUsable <= id)
		{
			for (uint16_t k = id; k < releaseResIdMask.size(); k++)
				RemoveIdInLUT(meshIdLUT, k);

			lastId = id;
			break;
		}

		std::swap(meshList[id], meshList[idUsable]);
		std::swap(meshViewList[id], meshViewList[idUsable]);
		std::swap(meshSubMeshCountList[id], meshSubMeshCountList[idUsable]);
		std::swap(csRefList_Mesh[id], csRefList_Mesh[idUsable]);
		std::swap(meshRefList_Dynamic[id], meshRefList_Dynamic[idUsable]);

		SwapAndRemoveIdInLUT(meshIdLUT, id, idUsable);

		releaseResIdMask[id] = false;
		releaseResIdMask[idUsable] = true;

	}

	for (size_t k = lastId; k < meshList.size(); k++)
		ReleaseDynamicUpload(meshRefList_Dynamic[k]);

	meshList.resize(lastId);
	meshViewList.resize(lastId);
	meshSubMeshCountList.resize(lastId);
	csRefList_Mesh.resize(lastId);
	meshRefList_Dynamic.resize(lastId);

	releaseResIdMask = {};
	releaseResIdMask.assign(meshList.size(), false);
}

void D3D12Renderer::ReleaseTexture(vector<bool>& releaseResIdMask)
{
	using namespace DataHub;


	releaseResIdMask.resize(textureList.size(), false);
	pendingDynamicTextureList.clear();

	uint16_t lastId = (uint16_t)textureList.size();

	for (uint16_t id = 0; id < releaseResIdMask.size(); id++)
	{
		if (!releaseResIdMask[id])
			continue;


		TexID idUsable = textureList.size() - 1;

		while (idUsable > id && releaseResIdMask[idUsable])
			idUsable--;

		if (idUsable <= id)
		{
			for (uint16_t k = id; k < releaseResIdMask.size(); k++)
				RemoveIdInLUT(textureIdLUT, k);

			lastId = id;
			break;
		}

		std::swap(textureList[id], textureList[idUsable]);
		std::swap(texRefList_CTex[id], texRefList_CTex[idUsable]);

		for (const auto& ref : texRefList_CTex[id])
			combinedTextureBodyList[ref.first].texId[ref.second] = id;

		const bool usableSTex = texRefMask_STex[idUsable];
		texRefMask_STex[idUsable] = texRefMask_STex[id];
		texRefMask_STex[id] = usableSTex;

		std::swap(singleTextureList[id], singleTextureList[idUsable]);
		std::swap(frameMarkList_STex[id], frameMarkList_STex[idUsable]);
		std::swap(texRefList_WTex[id], texRefList_WTex[idUsable]);
		std::swap(texRefList_Dynamic[id], texRefList_Dynamic[idUsable]);
		

		SwapAndRemoveIdInLUT(textureIdLUT, id, idUsable);

		releaseResIdMask[id] = false;
		releaseResIdMask[idUsable] = true;
		
	}

	
	for (size_t k = lastId; k < textureList.size(); k++)
	{
		ReleaseWritableTexture(texRefList_WTex[k]);
		ReleaseDynamicUpload(texRefList_Dynamic[k]);

		if (texRefMask_STex[k])
			rvHeap->UnSetSRV(singleTextureList[k].RVHeapIndex);
	}

	textureList.resize(lastId);
	texRefList_CTex.resize(lastId);
	texRefMask_STex.resize(lastId);
	singleTextureList.resize(lastId);
	frameMarkList_STex.resize(lastId);
	texRefList_WTex.resize(lastId);
	texRefList_Dynamic.resize(lastId);

	releaseResIdMask = {};
	releaseResIdMask.assign(textureList.size(), false);
}

void D3D12Renderer::ReleaseCSBuffer(vector<bool>& releaseResIdMask)
{
	using namespace DataHub;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;


	releaseResIdMask.resize(csBufferList.size(), false);
	pendingDynamicCSBufferList.clear();

	uint16_t lastId = (uint16_t)csBufferList.size();

	for (uint16_t id = 0; id < releaseResIdMask.size(); id++)
	{
		if (!releaseResIdMask[id])
			continue;


		uint16_t idUsable = csBufferList.size() - 1;

		while (idUsable > id && releaseResIdMask[idUsable])
			idUsable--;

		if (idUsable <= id)
		{
			for (uint16_t k = id; k < releaseResIdMask.size(); k++)
				RemoveIdInLUT(csBufferIdLUT, k);

			lastId = id;
			break;
		}

		std::swap(csBufferList[id], csBufferList[idUsable]);
		std::swap(csBufferViewList[id], csBufferViewList[idUsable]);
		std::swap(csBufferRefList_Dynamic[id], csBufferRefList_Dynamic[idUsable]);

		for (auto& ref : csRefList_Mesh)
		{
			if (ref == id)
				ref = idUsable;
			else if (ref == idUsable)
				ref = id;
		}

		SwapAndRemoveIdInLUT(csBufferIdLUT, id, idUsable);

		releaseResIdMask[id] = false;
		releaseResIdMask[idUsable] = true;
	}


	for (size_t k = lastId; k < csBufferList.size(); k++)
	{
		for (size_t m = 0; m < csRefList_Mesh.size(); m++)
		{
			if (csRefList_Mesh[m] != k)
				continue;

			DebugReport(RenderReport_Contract, L"[Link] 컴퓨트 버퍼 해제로 링크 메쉬 끊김 (빈 메쉬로)");
			UnlinkMesh((MeshID)m, retireSlot);
		}

		ReleaseDynamicUpload(csBufferRefList_Dynamic[k]);
	}

	csBufferList.resize(lastId);
	csBufferViewList.resize(lastId);
	csBufferRefList_Dynamic.resize(lastId);

	releaseResIdMask = {};
	releaseResIdMask.assign(csBufferList.size(), false);
}


void D3D12Renderer::ReleasePSOBody(vector<bool>& releaseResIdMask)
{
	using namespace DataHub;


	releaseResIdMask.resize(psoGeneratorList.size(), false);

	uint16_t lastId = (uint16_t)psoGeneratorList.size();

	for (uint16_t id = 0; id < releaseResIdMask.size(); id++)
	{
		if (!releaseResIdMask[id])
			continue;


		PSOID idUsable = psoGeneratorList.size() - 1;

		while (idUsable > id && releaseResIdMask[idUsable])
			idUsable--;

		if (idUsable <= id)
		{
			for (uint16_t k = id; k < releaseResIdMask.size(); k++)
				RemoveIdInLUT(drawPropIdLUT, k);

			lastId = id;
			break;
		}

		std::swap(psoGeneratorList[id], psoGeneratorList[idUsable]);

		SwapAndRemoveIdInLUT(drawPropIdLUT, id, idUsable);

		releaseResIdMask[id] = false;
		releaseResIdMask[idUsable] = true;

	}


	psoGeneratorList.resize(lastId);

	releaseResIdMask = {};
	releaseResIdMask.assign(psoGeneratorList.size(), false);
}

void D3D12Renderer::ReleaseCombinedTexture(vector<bool>& releaseResIdMask)
{
	using namespace DataHub;


	releaseResIdMask.resize(combinedTextureList.size(), false);

	uint16_t lastId = (uint16_t)combinedTextureList.size();

	for (uint16_t id = 0; id < releaseResIdMask.size(); id++)
	{
		if (!releaseResIdMask[id])
			continue;


		CTexID idUsable = combinedTextureList.size() - 1;

		while (idUsable > id && releaseResIdMask[idUsable])
			idUsable--;

		if (idUsable <= id)
		{
			for (uint16_t k = id; k < releaseResIdMask.size(); k++)
				RemoveIdInLUT(texPropIdLUT, k);

			lastId = id;
			break;
		}


		std::swap(combinedTextureList[id], combinedTextureList[idUsable]);
		std::swap(combinedTextureBodyList[id], combinedTextureBodyList[idUsable]);

		SwapAndRemoveIdInLUT(texPropIdLUT, id, idUsable);
		SwapCTexRef(texRefList_CTex, id, idUsable);

		releaseResIdMask[id] = false;
		releaseResIdMask[idUsable] = true;

	}

	for (size_t k = lastId; k < combinedTextureList.size(); k++)
	{
		if (combinedTextureList[k].RVHeapIndex != combinedTextureList[0].RVHeapIndex)
			rvHeap->UnSetSRV(combinedTextureList[k].RVHeapIndex, CTEX_COMBINED_SIZE);
		RemoveCTexRef(texRefList_CTex, (CTexID)k);
	}

	combinedTextureList.resize(lastId);
	combinedTextureBodyList.resize(lastId);
	
	releaseResIdMask = {};
	releaseResIdMask.assign(combinedTextureList.size(), false);
}

#pragma endregion


#pragma region Instant

void D3D12Renderer::ResizeTextureInstant()
{
	auto& rtInstantList = rtTextureInstantLists[cpuFrameIndex];
	auto& dsInstantList = dsTextureInstantLists[cpuFrameIndex];
	const uint16_t rtNeed = renderFrames[cpuFrameIndex].rtInstantNeedCount;
	const uint16_t dsNeed = renderFrames[cpuFrameIndex].dsInstantNeedCount;

	if (rtInstantList.size() >= rtNeed && dsInstantList.size() >= dsNeed)
		return;	

		
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();
	

	uint16_t rtExpandNeed;
	uint16_t dsExpandNeed;

	if (rtInstantList.size() > rtNeed)
		rtExpandNeed = 0;
	else
		rtExpandNeed = rtNeed - rtInstantList.size();

	if (dsInstantList.size() > dsNeed)
		dsExpandNeed = 0;
	else
		dsExpandNeed = dsNeed - dsInstantList.size();
		

	rtInstantList.reserve(rtNeed);
	rtSTexInstantLists[cpuFrameIndex].reserve(rtNeed);
	rtvInstantLists[cpuFrameIndex].reserve(rtNeed);

	dsInstantList.reserve(dsNeed);
	dsSTexInstantLists[cpuFrameIndex].reserve(dsNeed);
	dsvInstantLists[cpuFrameIndex].reserve(dsNeed);
	dsvReadOnlyInstantLists[cpuFrameIndex].reserve(dsNeed);


	#pragma region InstantBase
	
	D3D12_CLEAR_VALUE rtoptClear = {};
	rtoptClear.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	rtoptClear.Color[0] = rtoptClear.Color[1] = rtoptClear.Color[2] = rtoptClear.Color[3] = 0.0f;

	D3D12_RESOURCE_DESC rtTextureDesc = {};
	rtTextureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
	rtTextureDesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	rtTextureDesc.SampleDesc.Count = 1;
	rtTextureDesc.SampleDesc.Quality = 0;
	rtTextureDesc.MipLevels = 1;
	rtTextureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	rtTextureDesc.DepthOrArraySize = 1;
	rtTextureDesc.Width = bbWidth;
	rtTextureDesc.Height = bbHeight;

	D3D12_SHADER_RESOURCE_VIEW_DESC rtSViewdesc = {};
	rtSViewdesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	rtSViewdesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	rtSViewdesc.Texture2D.MipLevels = 1;
	rtSViewdesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;

	D3D12_RENDER_TARGET_VIEW_DESC rtvdesc = {};
	rtvdesc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	rtvdesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
	rtvdesc.Texture2D.MipSlice = 0;
	
	
	D3D12_CLEAR_VALUE dsoptClear = {};
	dsoptClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsoptClear.DepthStencil = D3D12_DEPTH_STENCIL_VALUE{1.0f, 0};

	D3D12_RESOURCE_DESC dsTextureDesc = {};
	dsTextureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	dsTextureDesc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	dsTextureDesc.SampleDesc.Count = 1;
	dsTextureDesc.SampleDesc.Quality = 0;
	dsTextureDesc.MipLevels = 1;
	dsTextureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	dsTextureDesc.DepthOrArraySize = 1;
	dsTextureDesc.Width = bbWidth;
	dsTextureDesc.Height = bbHeight;

	D3D12_SHADER_RESOURCE_VIEW_DESC dsSViewdesc = {};
	dsSViewdesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	dsSViewdesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
	dsSViewdesc.Texture2D.MipLevels = 1;
	dsSViewdesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvdesc = {};
	dsvdesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvdesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	dsvdesc.Texture2D.MipSlice = 0;

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvReaddesc = {};
	dsvReaddesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvReaddesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	dsvReaddesc.Texture2D.MipSlice = 0;
	dsvReaddesc.Flags = GetDSVReadOnlyFlags(dsvReaddesc.Format);

	#pragma endregion


	for (uint16_t i = 0; i < rtExpandNeed; i++)
	{
		DX12_TextureInstant rtInstant = {};

		rtInstant.usage = DX12_TextureUsage_RTV;

		HRESULT hr = device->CreateCommittedResource(
			&DEFAULT_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&rtTextureDesc,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
			&rtoptClear,
			IID_PPV_ARGS(&rtInstant.Tex));

		if (FAILED(hr))
		{
			DebugReport(DataHub::RenderReport_Limit, L"[Instant] RT 인스턴트 생성 실패 (메모리 부족?), 이번 프레임 무효");
			renderFrames[cpuFrameIndex].frameInvalidated = true;
			return;
		}

		UINT rtSViewIdx = 0, rtvIdx = 0;
		const bool rtSViewOk = rvHeap->SetSRV(rtInstant.Tex.Get(), &rtSViewdesc, rtSViewIdx);
		const bool rtvOk = rtSViewOk && rtvHeap->SetRTV(rtInstant.Tex.Get(), &rtvdesc, rtvIdx);

		if (!rtvOk)
		{
			if (rtSViewOk)
				rvHeap->UnSetSRV(rtSViewIdx);

			DebugReport(DataHub::RenderReport_Limit, L"[Instant] RT 인스턴트 뷰 자리 부족 (디스크립터 힙 한도), 이번 프레임 무효");
			renderFrames[cpuFrameIndex].frameInvalidated = true;
			return;
		}

		rtInstantList.emplace_back(std::move(rtInstant));

		rtSTexInstantLists[cpuFrameIndex].emplace_back(rtSViewIdx);
		rtvInstantLists[cpuFrameIndex].emplace_back(rtvIdx);
	}


	for (uint16_t i = 0; i < dsExpandNeed; i++)
	{
		DX12_TextureInstant dsInstant = {};

		dsInstant.usage = DX12_TextureUsage_DSV;

		HRESULT hr = device->CreateCommittedResource(
			&DEFAULT_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&dsTextureDesc,
			D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_DEPTH_READ,
			&dsoptClear,
			IID_PPV_ARGS(&dsInstant.Tex));

		if (FAILED(hr))
		{
			DebugReport(DataHub::RenderReport_Limit, L"[Instant] DS 인스턴트 생성 실패 (메모리 부족?), 이번 프레임 무효");
			renderFrames[cpuFrameIndex].frameInvalidated = true;
			return;
		}

		UINT dsSViewIdx = 0, dsvIdx = 0, dsvReadIdx = 0;
		const bool dsSViewOk = rvHeap->SetSRV(dsInstant.Tex.Get(), &dsSViewdesc, dsSViewIdx);
		const bool dsvOk = dsSViewOk && dsvHeap->SetDSV(dsInstant.Tex.Get(), &dsvdesc, dsvIdx);
		const bool dsvReadOk = dsvOk && dsvHeap->SetDSV(dsInstant.Tex.Get(), &dsvReaddesc, dsvReadIdx);

		if (!dsvReadOk)
		{
			if (dsSViewOk)
				rvHeap->UnSetSRV(dsSViewIdx);
			if (dsvOk)
				dsvHeap->UnSetDSV(dsvIdx);

			DebugReport(DataHub::RenderReport_Limit, L"[Instant] DS 인스턴트 뷰 자리 부족 (디스크립터 힙 한도), 이번 프레임 무효");
			renderFrames[cpuFrameIndex].frameInvalidated = true;
			return;
		}

		dsInstantList.emplace_back(std::move(dsInstant));

		dsSTexInstantLists[cpuFrameIndex].emplace_back(dsSViewIdx);
		dsvInstantLists[cpuFrameIndex].emplace_back(dsvIdx);
		dsvReadOnlyInstantLists[cpuFrameIndex].emplace_back(dsvReadIdx);
	}
}

#pragma endregion


#pragma region Helper

void D3D12Renderer::BeginUploadCommands()
{
	uploadCMDAllocator->Reset();
	renderCMDList_Master->Reset(uploadCMDAllocator.Get(), nullptr);
}

void D3D12Renderer::FlushUploadCommands()
{
	renderCMDList_Master->Close();

	ID3D12CommandList* cmdLists[] = {renderCMDList_Master.Get()};
	renderCMDQueue->ExecuteCommandLists(1, cmdLists);

	SignalFence();
	WaitGPUProcess();
}


bool D3D12Renderer::MarkOrBuildSingleTexture(TexID texId)
{
	if (!texRefMask_STex[texId])
	{
		DX12_Texture& texInfo = textureList[texId];
		D3D12_SHADER_RESOURCE_VIEW_DESC desc;
		UINT rvIndex;

		FillTextureSRVDesc(texInfo, desc);

		if (!rvHeap->SetSRV(texInfo.Tex.Get(), &desc, rvIndex))
			return false;

		singleTextureList[texId] = {rvIndex};
		texRefMask_STex[texId] = true;
	}

	frameMarkList_STex[texId] = static_cast<UINT16>(currentFrameCount % UINT16_MAX);

	return true;
}

void D3D12Renderer::BuildWritableTexture(const DX12_Texture& texture, const DataHub::Texture& src, DX12_WTexRef& ref)
{
	const DX12_TextureUsage newUsage = static_cast<DX12_TextureUsage>(src.usage);

	if (newUsage == DX12_TextureUsage_ReadOnly)
	{
		ReleaseWritableTexture(ref);
		return;
	}

	const bool is3DCompute = (texture.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D && newUsage == DX12_TextureUsage_UAV);

	if (texture.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D && !is3DCompute)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[WTex] 2D 가 아닌 텍스처의 쓰기 뷰 미지원 (3D 는 Compute 용도만, 쓰기 뷰 없이)");
		ReleaseWritableTexture(ref);
		return;
	}

	const bool inPlace = (ref.usage == newUsage);
	if (!inPlace)
		ReleaseWritableTexture(ref);

	UINT vIndex = inPlace ? writableTextureList[ref.idx].VHeapIndex : 0;
	bool allocated = true;

	D3D12_CLEAR_VALUE clear = {};
	D3D12_RESOURCE_STATES home;
	D3D12_RESOURCE_STATES write;

	if (newUsage == DX12_TextureUsage_RTV)
	{
		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc = {};
		rtvDesc.Format = texture.Format;

		clear.Format = rtvDesc.Format;
		memcpy(clear.Color, src.clearValue.color, sizeof(clear.Color));
		home = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		write = D3D12_RESOURCE_STATE_RENDER_TARGET;

		if (texture.ArraySize > 1)
		{
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
			rtvDesc.Texture2DArray.ArraySize = texture.ArraySize;
		}
		else
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

		if (inPlace)
			rtvHeap->UpdateRTV(vIndex, texture.Tex.Get(), &rtvDesc);
		else
			allocated = rtvHeap->SetRTV(texture.Tex.Get(), &rtvDesc, vIndex);
	}
	else if (newUsage == DX12_TextureUsage_UAV)
	{
		D3D12_UNORDERED_ACCESS_VIEW_DESC uavDesc = {};
		uavDesc.Format = texture.Format;

		home = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		write = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;

		if (is3DCompute)
		{
			uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE3D;
			uavDesc.Texture3D.WSize = texture.ArraySize;
		}
		else if (texture.ArraySize > 1)
		{
			uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
			uavDesc.Texture2DArray.ArraySize = texture.ArraySize;
		}
		else
			uavDesc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;

		if (inPlace)
			rvHeap->UpdateUAV(vIndex, texture.Tex.Get(), &uavDesc);
		else
			allocated = rvHeap->SetUAV(texture.Tex.Get(), &uavDesc, vIndex);
	}
	else
	{
		D3D12_DEPTH_STENCIL_VIEW_DESC dsvDescs[2] = {};
		dsvDescs[0].Format = GetDSVFormat(texture.Format);

		clear.Format = dsvDescs[0].Format;
		clear.DepthStencil = D3D12_DEPTH_STENCIL_VALUE{ src.clearValue.depth, src.clearValue.stencil };
		home = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_DEPTH_READ;
		write = D3D12_RESOURCE_STATE_DEPTH_WRITE;

		if (texture.ArraySize > 1)
		{
			dsvDescs[0].ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
			dsvDescs[0].Texture2DArray.ArraySize = texture.ArraySize;
		}
		else
			dsvDescs[0].ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;

		dsvDescs[1] = dsvDescs[0];
		dsvDescs[1].Flags = GetDSVReadOnlyFlags(dsvDescs[0].Format);

		if (inPlace)
		{
			dsvHeap->UpdateDSV(vIndex, texture.Tex.Get(), &dsvDescs[0]);
			dsvHeap->UpdateDSV(vIndex + 1, texture.Tex.Get(), &dsvDescs[1]);
		}
		else
		{
			ID3D12Resource* resList[2] = { texture.Tex.Get(), texture.Tex.Get() };
			D3D12_DEPTH_STENCIL_VIEW_DESC* descList[2] = { &dsvDescs[0], &dsvDescs[1] };
			allocated = dsvHeap->SetCombinedDSV(resList, descList, 2, vIndex);
		}
	}

	if (!allocated)
	{
		DebugReport(DataHub::RenderReport_Limit, L"[WTex] RTV / DSV / RV 힙 꽉참 (쓰기 뷰 없이)");
		return;
	}

	if (src.subresources.empty() && newUsage != DX12_TextureUsage_UAV)
	{
		const CD3DX12_RESOURCE_BARRIER toWrite = CD3DX12_RESOURCE_BARRIER::Transition(texture.Tex.Get(), home, write);
		const CD3DX12_RESOURCE_BARRIER toHome = CD3DX12_RESOURCE_BARRIER::Transition(texture.Tex.Get(), write, home);

		renderCMDList_Master->ResourceBarrier(1, &toWrite);

		if (newUsage == DX12_TextureUsage_RTV)
			renderCMDList_Master->ClearRenderTargetView(rtvHeap->GetCPUHandle(vIndex), clear.Color, 0, nullptr);
		else
			renderCMDList_Master->ClearDepthStencilView(dsvHeap->GetCPUHandle(vIndex), GetDSClearFlags(clear.Format), clear.DepthStencil.Depth, clear.DepthStencil.Stencil, 0, nullptr);

		renderCMDList_Master->ResourceBarrier(1, &toHome);
	}

	if (inPlace)
	{
		writableClearList[ref.idx] = clear;
		return;
	}

	uint16_t idx;

	if (!blankedIdxList_WTex.empty())
	{
		idx = blankedIdxList_WTex.back();
		blankedIdxList_WTex.pop_back();
		writableTextureList[idx] = { vIndex };
		writableClearList[idx] = clear;
	}
	else
	{
		idx = (uint16_t)writableTextureList.size();
		writableTextureList.push_back({ vIndex });
		writableClearList.push_back(clear);
	}

	ref = { newUsage, idx };
}

void D3D12Renderer::UnlinkMesh(MeshID meshId, UINT retireSlot)
{
	retiredMeshLists[retireSlot].push_back(std::move(meshList[meshId]));

	meshList[meshId] = {};
	meshViewList[meshId] = {};
	meshViewList[meshId].subMeshes.push_back(DX12_SubMesh{ 0, 0, 0 });
	DataHub::meshSubMeshCountList[meshId] = 1;
	csRefList_Mesh[meshId] = 0;
}

void D3D12Renderer::ReleaseWritableTexture(DX12_WTexRef& ref)
{
	if (ref.usage == DX12_TextureUsage_ReadOnly)
		return;

	const UINT vIndex = writableTextureList[ref.idx].VHeapIndex;

	if (ref.usage == DX12_TextureUsage_DSV)
		dsvHeap->UnSetDSV(vIndex, 2);
	else if (ref.usage == DX12_TextureUsage_UAV)
		rvHeap->UnSetSRV(vIndex);
	else
		rtvHeap->UnSetRTV(vIndex);

	writableTextureList[ref.idx] = {};
	blankedIdxList_WTex.push_back(ref.idx);
	ref = {};
}

void D3D12Renderer::BuildDynamicUpload(UINT64 dataSize, uint16_t& ref)
{
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const UINT64 alignMask = (UINT64)D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1;

	DX12_DynamicUpload dynamic;
	dynamic.slotSize = (dataSize + alignMask) & ~alignMask;

	auto bufferDesc = CD3DX12_RESOURCE_DESC::Buffer(dynamic.slotSize * FRAME_COUNT);
	const CD3DX12_RANGE noRead(0, 0);
	void* mapped = nullptr;

	if (FAILED(device->CreateCommittedResource(&UPLOAD_HEAP_PROPS, D3D12_HEAP_FLAG_NONE, &bufferDesc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&dynamic.Upload)))
		|| FAILED(dynamic.Upload->Map(0, &noRead, &mapped)))
	{
		DebugReport(DataHub::RenderReport_Contract, L"[Dynamic] 동적 업로드 버퍼 생성 실패 (일반 리소스로 동작)");
		return;
	}

	dynamic.mapped = (BYTE*)mapped;

	if (!blankedIdxList_Dynamic.empty())
	{
		ref = blankedIdxList_Dynamic.back();
		blankedIdxList_Dynamic.pop_back();
		dynamicUploadList[ref] = std::move(dynamic);
	}
	else
	{
		ref = (uint16_t)dynamicUploadList.size();
		dynamicUploadList.push_back(std::move(dynamic));
	}
}

void D3D12Renderer::BuildDynamicUpload(const DX12_MeshView& view, bool isDynamic, uint16_t& ref)
{
	ReleaseDynamicUpload(ref);

	if (!isDynamic)
		return;

	BuildDynamicUpload((UINT64)view.VBV.SizeInBytes + view.IBV.SizeInBytes, ref);
}

void D3D12Renderer::BuildDynamicUpload(const DX12_Texture& texture, bool isDynamic, uint16_t& ref)
{
	ReleaseDynamicUpload(ref);

	if (!isDynamic)
		return;

	const D3D12_RESOURCE_DESC desc = texture.Tex->GetDesc();
	const UINT subCount = desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? (UINT)desc.MipLevels : (UINT)desc.DepthOrArraySize * desc.MipLevels;

	UINT64 dataSize = 0;

	for (UINT s = 0; s < subCount; s++)
	{
		D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;
		UINT rowCount = 0;
		UINT64 rowSize = 0;
		dataSize = PlaceDynamicSubresource(desc, s, dataSize, footprint, rowCount, rowSize);
	}

	BuildDynamicUpload(dataSize, ref);

	if (ref != DYNAMIC_UPLOAD_NONE)
		dynamicUploadList[ref].subCount = subCount;
}

void D3D12Renderer::BuildDynamicUpload(const DX12_Buffer& buffer, bool isDynamic, uint16_t& ref)
{
	ReleaseDynamicUpload(ref);

	if (!isDynamic)
		return;

	BuildDynamicUpload((UINT64)buffer.stride * buffer.count, ref);
}

void D3D12Renderer::ReleaseDynamicUpload(uint16_t& ref)
{
	if (ref == DYNAMIC_UPLOAD_NONE)
		return;

	const UINT retireSlot = (cpuFrameIndex + FRAME_COUNT - 1) % FRAME_COUNT;

	retiredDynamicLists[retireSlot].push_back(std::move(dynamicUploadList[ref]));
	dynamicUploadList[ref] = {};
	blankedIdxList_Dynamic.push_back(ref);
	ref = DYNAMIC_UPLOAD_NONE;
}

UINT64 D3D12Renderer::PlaceDynamicSubresource(const D3D12_RESOURCE_DESC& desc, UINT subresource, UINT64 offset,
	D3D12_PLACED_SUBRESOURCE_FOOTPRINT& footprint, UINT& rowCount, UINT64& rowSize)
{
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();

	const UINT64 alignMask = (UINT64)D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT - 1;
	const UINT64 aligned = (offset + alignMask) & ~alignMask;

	device->GetCopyableFootprints(&desc, subresource, 1, aligned, &footprint, &rowCount, &rowSize, nullptr);

	return footprint.Offset + (UINT64)footprint.Footprint.RowPitch * rowCount * footprint.Footprint.Depth;
}


bool D3D12Renderer::CreateMeshResource(const DataHub::Mesh& src, DX12_Mesh& mesh, DX12_MeshView& view, vector<ComPtr<ID3D12Resource>>& uploadBufferList, DX12_AsyncLoadBatch* asyncBatch)
{
	using namespace DataHub;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();
	ID3D12GraphicsCommandList* cmd = asyncBatch != nullptr ? copyCMDList.Get() : renderCMDList_Master.Get();

	const CD3DX12_RANGE readRange(0, 0);
	UINT8* pDataBegin;


	const void* vertexData = nullptr;
	UINT vertexCount = 0;
	UINT stride = 0;

	switch (src.vertexType)
	{
	case VertexType_Simple:
		vertexData = src.verticesSimple.data();
		vertexCount = (UINT)src.verticesSimple.size();
		stride = sizeof(VertexSimple);
		break;

	case VertexType_Static:
		vertexData = src.verticesStatic.data();
		vertexCount = (UINT)src.verticesStatic.size();
		stride = sizeof(VertexStatic);
		break;

	case VertexType_Skinned:
		vertexData = src.verticesSkinned.data();
		vertexCount = (UINT)src.verticesSkinned.size();
		stride = sizeof(VertexSkinned);
		break;

	default:
		break;
	}

	if (vertexData == nullptr || vertexCount == 0 || src.indices.empty())
		return false;


	mesh = {};
	view = {};
	mesh.vertexType = src.vertexType;
	mesh.vertexCount = vertexCount;

	const UINT64 sizeofVertices = (UINT64)vertexCount * stride;


	ComPtr<ID3D12Resource> uploadVertexBuffer;
	auto vtxResDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeofVertices);

	HRESULT hr = device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&vtxResDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(&mesh.VB)
	);

	if (SUCCEEDED(hr))
	{
		hr = device->CreateCommittedResource(
			&UPLOAD_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&vtxResDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&uploadVertexBuffer)
		);
	}

	if (FAILED(hr))
	{
		LoadReport(asyncBatch, RenderReport_Contract, L"[Mesh] 버텍스 버퍼 생성 실패");
		return false;
	}

	uploadVertexBuffer->Map(0, &readRange, (void**)(&pDataBegin));
	memcpy(pDataBegin, vertexData, sizeofVertices);
	uploadVertexBuffer->Unmap(0, nullptr);

	view.VBV.BufferLocation = mesh.VB->GetGPUVirtualAddress();
	view.VBV.StrideInBytes = stride;
	view.VBV.SizeInBytes = (UINT)sizeofVertices;

	cmd->CopyBufferRegion(mesh.VB.Get(), 0, uploadVertexBuffer.Get(), 0, sizeofVertices);

	if (asyncBatch == nullptr)
	{
		auto vtxResBar = CD3DX12_RESOURCE_BARRIER::Transition(
			mesh.VB.Get(),
			D3D12_RESOURCE_STATE_COPY_DEST,
			D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER
		);
		cmd->ResourceBarrier(1, &vtxResBar);
	}


	uploadBufferList.push_back(std::move(uploadVertexBuffer));


	if (!CreateIndexResource(src.indices, src.subMeshes, vertexCount, mesh, view, uploadBufferList, asyncBatch))
	{
		uploadBufferList.push_back(mesh.VB);
		return false;
	}

	return true;
}

bool D3D12Renderer::CreateIndexResource(const std::vector<DataHub::VIndex>& indices, const std::vector<DataHub::SubMesh>& subMeshes, UINT vertexCount, DX12_Mesh& mesh, DX12_MeshView& view, vector<ComPtr<ID3D12Resource>>& uploadBufferList, DX12_AsyncLoadBatch* asyncBatch)
{
	using namespace DataHub;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();
	ID3D12GraphicsCommandList* cmd = asyncBatch != nullptr ? copyCMDList.Get() : renderCMDList_Master.Get();

	const CD3DX12_RANGE readRange(0, 0);
	UINT8* pDataBegin;

	const UINT indexCount = (UINT)indices.size();

	if (indexCount == 0)
		return false;

	mesh.indexCount = indexCount;

	const UINT64 sizeofIndices = (UINT64)indexCount * sizeof(VIndex);


	ComPtr<ID3D12Resource> uploadIndexBuffer;
	auto idxResDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeofIndices);

	HRESULT hr = device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&idxResDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(&mesh.IB)
	);

	if (SUCCEEDED(hr))
	{
		hr = device->CreateCommittedResource(
			&UPLOAD_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&idxResDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&uploadIndexBuffer)
		);
	}

	if (FAILED(hr))
	{
		LoadReport(asyncBatch, RenderReport_Contract, L"[Mesh] 인덱스 버퍼 생성 실패");
		return false;
	}

	uploadIndexBuffer->Map(0, &readRange, (void**)(&pDataBegin));
	memcpy(pDataBegin, indices.data(), sizeofIndices);
	uploadIndexBuffer->Unmap(0, nullptr);

	view.IBV.BufferLocation = mesh.IB->GetGPUVirtualAddress();
	view.IBV.Format = MESH_INDEX_FORMAT;
	view.IBV.SizeInBytes = (UINT)sizeofIndices;

	cmd->CopyBufferRegion(mesh.IB.Get(), 0, uploadIndexBuffer.Get(), 0, sizeofIndices);

	if (asyncBatch == nullptr)
	{
		auto idxResBar = CD3DX12_RESOURCE_BARRIER::Transition(
			mesh.IB.Get(),
			D3D12_RESOURCE_STATE_COPY_DEST,
			D3D12_RESOURCE_STATE_INDEX_BUFFER
		);
		cmd->ResourceBarrier(1, &idxResBar);
	}


	view.subMeshes.clear();

	if (subMeshes.empty())
	{
		view.subMeshes.push_back(DX12_SubMesh{ 0, indexCount, 0 });
	}
	else
	{
		for (size_t s = 0; s < subMeshes.size(); s++)
		{
			const SubMesh& subSrc = subMeshes[s];
			DX12_SubMesh sub = { subSrc.indexStart, subSrc.indexCount, (INT)subSrc.baseVertex };

			if (sub.indexStart >= indexCount || subSrc.baseVertex >= vertexCount)
			{
				LoadReport(asyncBatch, DataHub::RenderReport_Contract, L"[Mesh] 서브메쉬 시작이 인덱스 / 정점 범위 밖 (빈 서브메쉬로)");
				sub.indexStart = 0;
				sub.indexCount = 0;
			}
			else if (sub.indexStart + sub.indexCount > indexCount)
			{
				LoadReport(asyncBatch, DataHub::RenderReport_Contract, L"[Mesh] 서브메쉬 끝이 인덱스 범위 밖 (잘라냄)");
				sub.indexCount = indexCount - sub.indexStart;
			}

			view.subMeshes.push_back(sub);
		}
	}


	uploadBufferList.push_back(std::move(uploadIndexBuffer));

	return true;
}

bool D3D12Renderer::CreateBufferResource(const DataHub::ComputeBuffer& src, DX12_Buffer& buffer, DX12_BufferView& view, vector<ComPtr<ID3D12Resource>>& uploadBufferList, DX12_AsyncLoadBatch* asyncBatch)
{
	ID3D12Device* device = D3D12Core::getInstance().GetDevice();
	ID3D12GraphicsCommandList* cmd = asyncBatch != nullptr ? copyCMDList.Get() : renderCMDList_Master.Get();

	const UINT64 sizeofData = (UINT64)src.stride * src.count;

	if (src.stride == 0 || src.stride % 4 != 0 || src.count == 0)
		return false;

	if (!src.data.empty() && src.data.size() != sizeofData)
		return false;


	buffer = {};
	view = {};
	buffer.stride = src.stride;
	buffer.count = src.count;

	auto resDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeofData, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);

	ComPtr<ID3D12Resource> uploadBuffer;
	auto uploadDesc = CD3DX12_RESOURCE_DESC::Buffer(sizeofData);

	HRESULT hr = device->CreateCommittedResource(
		&DEFAULT_HEAP_PROPS,
		D3D12_HEAP_FLAG_NONE,
		&resDesc,
		D3D12_RESOURCE_STATE_COMMON,
		nullptr,
		IID_PPV_ARGS(&buffer.Res)
	);

	if (SUCCEEDED(hr) && !src.data.empty())
	{
		hr = device->CreateCommittedResource(
			&UPLOAD_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&uploadDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&uploadBuffer)
		);
	}

	if (FAILED(hr))
	{
		LoadReport(asyncBatch, DataHub::RenderReport_Contract, L"[CSBuffer] 버퍼 생성 실패");
		return false;
	}

	view.address = buffer.Res->GetGPUVirtualAddress();


	if (src.data.empty())
	{
		if (asyncBatch == nullptr)
		{
			auto resBar = CD3DX12_RESOURCE_BARRIER::Transition(
				buffer.Res.Get(),
				D3D12_RESOURCE_STATE_COMMON,
				CSBUFFER_HOME_STATE
			);
			cmd->ResourceBarrier(1, &resBar);
		}

		return true;
	}


	const CD3DX12_RANGE readRange(0, 0);
	UINT8* pDataBegin;

	uploadBuffer->Map(0, &readRange, (void**)(&pDataBegin));
	memcpy(pDataBegin, src.data.data(), sizeofData);
	uploadBuffer->Unmap(0, nullptr);

	cmd->CopyBufferRegion(buffer.Res.Get(), 0, uploadBuffer.Get(), 0, sizeofData);

	if (asyncBatch == nullptr)
	{
		auto resBar = CD3DX12_RESOURCE_BARRIER::Transition(
			buffer.Res.Get(),
			D3D12_RESOURCE_STATE_COPY_DEST,
			CSBUFFER_HOME_STATE
		);
		cmd->ResourceBarrier(1, &resBar);
	}


	uploadBufferList.push_back(std::move(uploadBuffer));

	return true;
}

bool D3D12Renderer::CreateTextureResource(const DataHub::Texture& src, DX12_Texture& texture, vector<ComPtr<ID3D12Resource>>& uploadBufferList, DX12_AsyncLoadBatch* asyncBatch)
{
	using namespace DataHub;

	ID3D12Device* device = D3D12Core::getInstance().GetDevice();
	ID3D12GraphicsCommandList* cmd = asyncBatch != nullptr ? copyCMDList.Get() : renderCMDList_Master.Get();

	auto& data = src.data;


	D3D12_CLEAR_VALUE optClear = {};
	D3D12_CLEAR_VALUE* pOptClear = nullptr;
	D3D12_RESOURCE_STATES resState = {};


	D3D12_RESOURCE_DESC textureDesc = {};

	switch (src.usage)
	{
	default:
	case TextureUsage_ReadOnly:
		textureDesc.Flags = D3D12_RESOURCE_FLAG_NONE;
		textureDesc.Format = ToDXGI(data.format);

		resState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		break;

	case TextureUsage_RT:
		textureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
		textureDesc.Format = ToDXGI(data.format);

		optClear.Format = textureDesc.Format;
		memcpy(optClear.Color, src.clearValue.color, sizeof(optClear.Color));
		pOptClear = &optClear;

		resState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
		break;

	case TextureUsage_DS:
		textureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
		textureDesc.Format = GetDSFormat(data.format);

		optClear.Format = GetDSVFormat(textureDesc.Format);
		optClear.DepthStencil = D3D12_DEPTH_STENCIL_VALUE{ src.clearValue.depth, src.clearValue.stencil };
		pOptClear = &optClear;

		resState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_DEPTH_READ;
		break;

	case TextureUsage_Compute:
		textureDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		textureDesc.Format = ToDXGI(data.format);

		resState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
		break;
	}

	if (textureDesc.Format == DXGI_FORMAT_UNKNOWN)
	{
		LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 포맷 UNKNOWN (표에 없는 포맷 / DS 인데 깊이 포맷 아님)");
		return false;
	}

	textureDesc.SampleDesc.Count = 1;
	textureDesc.SampleDesc.Quality = 0;

	textureDesc.MipLevels = data.mipLevels;
	textureDesc.Width = data.width;
	textureDesc.Height = data.height;


	switch (data.textureType)
	{
	default:
	case TextureType_2D:
		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		textureDesc.DepthOrArraySize = data.arraySize;
		break;

	case TextureType_Cube:
		if (data.arraySize < 6 || data.arraySize % 6 != 0)
		{
			LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] Cube 타입인데 arraySize 가 6의 배수가 아님");
			return false;
		}

		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
		textureDesc.DepthOrArraySize = data.arraySize;
		break;

	case TextureType_1D:
		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE1D;
		textureDesc.DepthOrArraySize = data.arraySize;
		break;

	case TextureType_3D:
		textureDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D;
		textureDesc.DepthOrArraySize = data.depth;
		break;
	}


	ComPtr<ID3D12Resource> resource;

	const UINT numSubresources = (UINT)src.subresources.size();
	const UINT expectedSubresources = data.mipLevels * (textureDesc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? 1 : data.arraySize);

	if (numSubresources != 0 && numSubresources != expectedSubresources)
	{
		LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 서브리소스 수가 mipLevels * arraySize 와 다름 (3D 는 mipLevels)");
		return false;
	}

	if (numSubresources == 0)
	{
		HRESULT hr = device->CreateCommittedResource(
			&DEFAULT_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&textureDesc,
			resState,
			pOptClear,
			IID_PPV_ARGS(&resource));

		if (FAILED(hr))
		{
			LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 텍스처 리소스 생성 실패 (포맷 / 용도 / 차원 / 크기 조합 확인)");
			return false;
		}
	}
	else
	{
		HRESULT hr = device->CreateCommittedResource(
			&DEFAULT_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&textureDesc,
			asyncBatch != nullptr ? D3D12_RESOURCE_STATE_COMMON : D3D12_RESOURCE_STATE_COPY_DEST,
			pOptClear,
			IID_PPV_ARGS(&resource));

		if (FAILED(hr))
		{
			LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 텍스처 리소스 생성 실패 (포맷 / 용도 / 차원 / 크기 조합 확인)");
			return false;
		}


		const UINT64 uploadTextureSize = GetRequiredIntermediateSize(resource.Get(), 0, numSubresources);
		ComPtr<ID3D12Resource> uploadTexture;

		auto resDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadTextureSize);

		hr = device->CreateCommittedResource(
			&UPLOAD_HEAP_PROPS,
			D3D12_HEAP_FLAG_NONE,
			&resDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&uploadTexture));

		if (FAILED(hr))
		{
			LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 텍스처 업로드 버퍼 생성 실패");
			return false;
		}


		vector<D3D12_SUBRESOURCE_DATA> subResData(numSubresources, {});

		const std::byte* base = src.rawData.data();
		for (size_t i = 0; i < numSubresources; ++i)
		{
			subResData[i].pData = base + src.subresources[i].offset;
			subResData[i].RowPitch = static_cast<LONG_PTR>(src.subresources[i].rowPitch);
			subResData[i].SlicePitch = static_cast<LONG_PTR>(src.subresources[i].slicePitch);
		}


		const UINT64 uploaded = UpdateSubresources(cmd, resource.Get(), uploadTexture.Get(),
							0,
							0, numSubresources,
							subResData.data());

		if (uploaded == 0)
		{
			LoadReport(asyncBatch, RenderReport_Contract, L"[Tex] 텍스처 데이터 업로드 실패 (서브리소스 크기 / pitch 확인)");
			return false;
		}


		if (asyncBatch == nullptr)
		{
			auto resBar = CD3DX12_RESOURCE_BARRIER::Transition(
				resource.Get(),
				D3D12_RESOURCE_STATE_COPY_DEST,
				resState
			);

			cmd->ResourceBarrier(1, &resBar);
		}


		uploadBufferList.push_back(move(uploadTexture));
	}


	texture = DX12_Texture{
		move(resource),
		textureDesc.DepthOrArraySize,
		textureDesc.MipLevels,
		textureDesc.Format,
		textureDesc.Dimension,
		data.textureType == TextureType_Cube
	};

	return true;
}

bool D3D12Renderer::BuildCombinedView(const DataHub::TextureProp& prop, UINT& rvStartIndex)
{
	D3D12_SHADER_RESOURCE_VIEW_DESC descList[CTEX_COMBINED_SIZE] = {};
	D3D12_SHADER_RESOURCE_VIEW_DESC* srvDescList[CTEX_COMBINED_SIZE] = {};
	ID3D12Resource* subresList[CTEX_COMBINED_SIZE] = {};

	for (size_t i = 0; i < CTEX_COMBINED_SIZE; i++)
	{
		const TexID texId = prop.texId[i];

		if (texId >= textureList.size())
		{
			subresList[i] = textureList[0].Tex.Get();
			DebugReport(DataHub::RenderReport_Contract, L"[CTex] texProp 의 texId 범위 밖 (기본 텍스처로 대체)");
			continue;
		}

		if (releaseTexIdMask[texId])
		{
			subresList[i] = textureList[0].Tex.Get();
			DebugReport(DataHub::RenderReport_Contract, L"[CTex] 삭제된 텍스처를 texProp 이 참조 (기본 텍스처로 대체)");
			continue;
		}

		const DX12_Texture& texInfo = textureList[texId];

		subresList[i] = texInfo.Tex.Get();
		srvDescList[i] = &descList[i];

		FillTextureSRVDesc(texInfo, descList[i]);
		if (prop.texMipLevels[i] != 0)
			descList[i].Texture2D.MipLevels = prop.texMipLevels[i];
	}

	return rvHeap->SetCombinedSRV(subresList, srvDescList, CTEX_COMBINED_SIZE, rvStartIndex);
}

bool D3D12Renderer::CheckTextureTypes(PSOID psoId, OutputSignatureID sigId, CTexID cTexId)
{
	using namespace DataHub;

	if (psoId >= psoGeneratorList.size() || sigId >= outputSigCount || cTexId >= combinedTextureBodyList.size())
		return true;

	const PSOBody& body = psoGeneratorList[psoId].psoBody;
	const Action_OutputLayout layout = UnpackOutputSignature(outputSigIds[sigId]).outputLayout;
	const uint8_t variant = ShaderVariantPS(layout, body.blendType == DrawProp_BlendType_AlphaClip);

	const uint8_t* shaderTypes = nullptr;

	for (size_t i = 0; i < compiledShaderList.size(); i++)
	{
		if (compiledShaderList[i].shaderId == body.PSId && compiledShaderList[i].variant == variant)
		{
			shaderTypes = compiledShaderList[i].texTypes;
			break;
		}
	}

	if (shaderTypes == nullptr)
		return true;

	const TextureProp& prop = combinedTextureBodyList[cTexId];

	for (size_t s = 0; s < CTEX_COMBINED_SIZE; s++)
	{
		if (shaderTypes[s] == 0)
			continue;

		const TexID texId = prop.texId[s];

		D3D12_SHADER_RESOURCE_VIEW_DESC desc = {};
		desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;

		if (texId < textureList.size() && !(texId < releaseTexIdMask.size() && releaseTexIdMask[texId]))
			FillTextureSRVDesc(textureList[texId], desc);

		if ((uint8_t)desc.ViewDimension != shaderTypes[s])
			return false;
	}

	return true;
}


bool D3D12Renderer::CompileShader(ShaderID shaderId, uint8_t variant, ComPtr<IDxcBlob>& outBlob)
{
	using namespace DataHub;

	if (shaderId >= shaderList.size() || dxcCompiler == nullptr)
		return false;

	const auto& [filename, type] = shaderList[shaderId];


	ComPtr<IDxcBlobEncoding> source;
	HRESULT hr = dxcUtils->LoadFile(filename.c_str(), nullptr, &source);

	if (FAILED(hr))
	{
		DebugReport(RenderReport_Contract, L"[Shader] 파일 로드 실패");

		#ifdef _DEBUG
		OutputDebugStringW(filename.c_str());
		OutputDebugStringW(L"\n");
		#endif

		return false;
	}

	DxcBuffer sourceBuffer = { source->GetBufferPointer(), source->GetBufferSize(), DXC_CP_ACP };


	static const wchar_t* VS_PROFILES[] = { L"vs_6_0", L"vs_6_1", L"vs_6_2", L"vs_6_3", L"vs_6_4", L"vs_6_5", L"vs_6_6" };
	static const wchar_t* PS_PROFILES[] = { L"ps_6_0", L"ps_6_1", L"ps_6_2", L"ps_6_3", L"ps_6_4", L"ps_6_5", L"ps_6_6" };
	static const wchar_t* CS_PROFILES[] = { L"cs_6_0", L"cs_6_1", L"cs_6_2", L"cs_6_3", L"cs_6_4", L"cs_6_5", L"cs_6_6" };

	const size_t smIdx = (size_t)(shaderModel - D3D_SHADER_MODEL_6_0);

	const wchar_t* entry;
	const wchar_t* profile;

	switch (type)
	{
	case ShaderType_VS:	entry = L"VSMain";	profile = VS_PROFILES[smIdx];	break;
	case ShaderType_PS:	entry = L"PSMain";	profile = PS_PROFILES[smIdx];	break;
	case ShaderType_CS:	entry = L"CSMain";	profile = CS_PROFILES[smIdx];	break;
	default:			return false;
	}


	const wchar_t* macro = nullptr;
	const wchar_t* clipMacro = nullptr;

	if (variant != SHADER_VARIANT_NONE)
	{
		if (type == ShaderType_VS)
		{
			switch ((VertexType)(variant - 1))
			{
			case VertexType_Static:		macro = L"VERTEX_STATIC=1";		break;
			case VertexType_Skinned:	macro = L"VERTEX_SKINNED=1";	break;
			case VertexType_Simple:		macro = L"VERTEX_SIMPLE=1";		break;
			default: break;
			}
		}
		else
		{
			switch ((Action_OutputLayout)(variant & ~SHADER_VARIANT_PS_ALPHACLIP))
			{
			case OutputLayout_DepthOnly:	macro = L"OUTPUT_DEPTHONLY=1";	break;
			case OutputLayout_Color:		macro = L"OUTPUT_COLOR=1";		break;
			case OutputLayout_ColorId:		macro = L"OUTPUT_COLORID=1";	break;
			case OutputLayout_GBuffer:		macro = L"OUTPUT_GBUFFER=1";	break;
			case OutputLayout_Id:			macro = L"OUTPUT_ID=1";		break;
			case OutputLayout_DebugMask:	macro = L"OUTPUT_DEBUGMASK=1";	break;
			default: break;
			}

			if ((variant & SHADER_VARIANT_PS_ALPHACLIP) != 0)
				clipMacro = L"ALPHA_CLIP=1";
		}
	}


	std::wstring shaderDir = L".";
	const size_t shaderDirEnd = filename.find_last_of(L"\\/");

	if (shaderDirEnd != std::wstring::npos)
		shaderDir = filename.substr(0, shaderDirEnd);


	std::vector<LPCWSTR> args;
	args.push_back(L"-E");	args.push_back(entry);
	args.push_back(L"-T");	args.push_back(profile);
	args.push_back(L"-I");	args.push_back(defaultShaderDir.c_str());
	args.push_back(L"-I");	args.push_back(shaderDir.c_str());

	#ifdef _DEBUG
	args.push_back(L"-Zi");
	args.push_back(L"-Od");
	args.push_back(L"-Qembed_debug");
	#else
	args.push_back(L"-O3");
	#endif

	wchar_t slotMacro[40];
	swprintf_s(slotMacro, L"TEXPROP_SLOT_COUNT=%u", (UINT)CTEX_COMBINED_SIZE);
	args.push_back(L"-D");
	args.push_back(slotMacro);

	if (macro != nullptr)
	{
		args.push_back(L"-D");
		args.push_back(macro);
	}
	if (clipMacro != nullptr)
	{
		args.push_back(L"-D");
		args.push_back(clipMacro);
	}


	ComPtr<IDxcResult> result;
	hr = dxcCompiler->Compile(&sourceBuffer, args.data(), (UINT32)args.size(), dxcIncludeHandler.Get(), IID_PPV_ARGS(&result));

	if (FAILED(hr) || result == nullptr)
	{
		DebugReport(DataHub::RenderReport_Contract, L"[Shader] DXC Compile 호출 실패");
		return false;
	}

	#ifdef _DEBUG
	ComPtr<IDxcBlobUtf8> errors;
	result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&errors), nullptr);

	if (errors != nullptr && errors->GetStringLength() > 0)
	{
		OutputDebugStringW(L"[Shader] ");
		OutputDebugStringW(filename.c_str());
		if (macro != nullptr) { OutputDebugStringW(L" -D "); OutputDebugStringW(macro); }
		if (clipMacro != nullptr) { OutputDebugStringW(L" -D "); OutputDebugStringW(clipMacro); }
		OutputDebugStringW(L"\n");
		OutputDebugStringA(errors->GetStringPointer());
		OutputDebugStringA("\n");
	}
	#endif

	HRESULT status = S_OK;
	result->GetStatus(&status);

	if (FAILED(status))
	{
		DebugReport(RenderReport_Contract, L"[Shader] 컴파일 실패 (에러 내용은 디버그 빌드 출력창)");
		return false;
	}

	hr = result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&outBlob), nullptr);

	return SUCCEEDED(hr) && outBlob != nullptr;
}

IDxcBlob* D3D12Renderer::GetCompiledShader(ShaderID shaderId, uint8_t variant)
{
	using namespace DataHub;

	for (size_t i = 0; i < compiledShaderList.size(); i++)
	{
		const DX12_CompiledShader& entry = compiledShaderList[i];

		if (entry.shaderId == shaderId && entry.variant == variant)
			return entry.failed ? nullptr : entry.blob.Get();
	}

	if (shaderId >= shaderList.size())
		return nullptr;


	DX12_CompiledShader entry = {};
	entry.shaderId = shaderId;
	entry.variant = variant;
	entry.failed = !CompileShader(shaderId, variant, entry.blob);


	const uint8_t layoutVariant = (uint8_t)(variant & ~SHADER_VARIANT_PS_ALPHACLIP);

	if (!entry.failed && shaderList[shaderId].second == ShaderType_PS)
	{
		DxcBuffer objectBuffer = { entry.blob->GetBufferPointer(), entry.blob->GetBufferSize(), 0 };
		ComPtr<ID3D12ShaderReflection> reflection;
		HRESULT hr = dxcUtils->CreateReflection(&objectBuffer, IID_PPV_ARGS(&reflection));

		D3D12_SHADER_DESC shaderDesc = {};

		if (SUCCEEDED(hr))
			reflection->GetDesc(&shaderDesc);

		bool slotOver = false;

		for (UINT r = 0; r < shaderDesc.BoundResources; r++)
		{
			D3D12_SHADER_INPUT_BIND_DESC bind = {};
			reflection->GetResourceBindingDesc(r, &bind);

			if (bind.Type != D3D_SIT_TEXTURE || bind.Space != 1)
				continue;

			const bool unbounded = bind.BindCount == 0 || bind.BindCount == UINT_MAX;
			const UINT64 bindEnd = unbounded ? CTEX_COMBINED_SIZE : (UINT64)bind.BindPoint + bind.BindCount;

			if (bind.BindPoint >= CTEX_COMBINED_SIZE || bindEnd > CTEX_COMBINED_SIZE)
				slotOver = true;

			for (UINT64 s = bind.BindPoint; s < bindEnd && s < CTEX_COMBINED_SIZE; s++)
				entry.texTypes[s] = (uint8_t)bind.Dimension;
		}

		if (slotOver)
		{
			DebugReport(DataHub::RenderReport_Contract, L"[Shader] PS 가 texProp 칸 수 (TEXPROP_SLOT_COUNT) 를 넘는 칸을 선언함 (셰이더 무효)");
			entry.failed = true;
		}

		if (!entry.failed && layoutVariant != SHADER_VARIANT_NONE)
		{
			uint8_t writtenMask = 0;

			for (UINT p = 0; p < shaderDesc.OutputParameters; p++)
			{
				D3D12_SIGNATURE_PARAMETER_DESC param = {};
				reflection->GetOutputParameterDesc(p, &param);

				if (param.SystemValueType == D3D_NAME_TARGET && param.Register < RENDER_TARGET_MAX)
					writtenMask |= (uint8_t)(1 << param.Register);
			}

			const uint8_t expectMask = OutputLayoutTargetMask((Action_OutputLayout)layoutVariant);

			if (FAILED(hr) || writtenMask != expectMask)
			{
				DebugReport(DataHub::RenderReport_Contract, L"[Shader] PS 의 SV_TARGET 집합이 출력 레이아웃과 다름 (변형 무효)");
				entry.failed = true;
			}
		}
	}


	compiledShaderList.push_back(entry);

	return entry.failed ? nullptr : compiledShaderList.back().blob.Get();
}

ID3D12PipelineState* D3D12Renderer::GetComputePSO(ShaderID csId)
{
	using namespace DataHub;

	if (csId == 0)
		return nullptr;

	if (csId >= shaderList.size() || shaderList[csId].second != ShaderType_CS)
	{
		DebugReport(RenderReport_Contract, L"[PSO] 컴퓨트 셰이더 id 범위 밖 / 컴퓨트 셰이더가 아님 (디스패치 안함)");
		return nullptr;
	}

	if (computePSOList.size() <= csId)
		computePSOList.resize((size_t)csId + 1);

	DX12_ComputePSO& entry = computePSOList[csId];

	if (entry.pso != nullptr || entry.failed)
		return entry.pso.Get();


	IDxcBlob* blob = GetCompiledShader(csId, SHADER_VARIANT_NONE);

	if (blob == nullptr)
	{
		entry.failed = true;
		DebugReport(RenderReport_Contract, L"[PSO] 컴퓨트 셰이더 컴파일 실패 (해당 디스패치 스킵됨)");
		return nullptr;
	}


	D3D12_COMPUTE_PIPELINE_STATE_DESC psoDesc = {};
	psoDesc.pRootSignature = computeRootSig.Get();
	psoDesc.CS = { blob->GetBufferPointer(), blob->GetBufferSize() };

	HRESULT hr = D3D12Core::getInstance().GetDevice()->CreateComputePipelineState(&psoDesc, IID_PPV_ARGS(&entry.pso));

	if (FAILED(hr))
	{
		entry.pso.Reset();
		entry.failed = true;
		DebugReport(RenderReport_Contract, L"[PSO] 컴퓨트 PSO 생성 실패 (해당 디스패치 스킵됨)");
	}

	return entry.pso.Get();
}


OutputSignatureID D3D12Renderer::GetOutputSignatureId(DX12_OutputSignature outputSig)
{
	using namespace DataHub;

	for (OutputSignatureID i = 1; i < outputSigCount; i++)
	{
		if (outputSigIds[i].RTFormats == outputSig.RTFormats
			&& outputSigIds[i].RTBlendNDSFormat == outputSig.RTBlendNDSFormat)
			return i;
	}

	if (outputSigCount >= OUTPUT_SIGNATURE_MAX)
	{
		DebugReport(DataHub::RenderReport_Limit, L"[Sig] 출력 시그니처 꽉참 (OUTPUT_SIGNATURE_MAX 늘려야 함, 해당 액션 스킵됨)");
		return OUTPUT_SIGNATURE_INVALID;
	}


	const OutputSignatureID newId = outputSigCount;
	outputSigCount++;

	outputSigIds[newId] = outputSig;

	const DX12_OutputSignatureDesc desc = UnpackOutputSignature(outputSig);
	array<bool, RENDER_TARGET_MAX>& blendable = outputSigBlendableMasks[newId];

	for (uint8_t r = 0; r < RENDER_TARGET_MAX; r++)
	{
		if (desc.rtFormats[r] == DXGI_FORMAT_UNKNOWN)
		{
			blendable[r] = false;
			continue;
		}

		blendable[r] = IsFormatBlendable(desc.rtFormats[r]);

		if (!blendable[r]
			&& desc.rtBlendOpts[r] != Action_Output_BlendOption_ByBlendType
			&& desc.rtBlendOpts[r] != Action_Output_BlendOption_ForceNone)
			DebugReport(DataHub::RenderReport_Contract, L"[Sig] 블렌드 안되는 포맷 칸에 Force 블렌드 (None 으로 대체됨)");
	}

	return newId;
}


bool D3D12Renderer::IsFormatBlendable(DXGI_FORMAT format)
{

	const uint8_t key = (uint8_t)format;

	if (formatBlendableCache[key] == 0)
	{
		ID3D12Device* device = D3D12Core::getInstance().GetDevice();

		D3D12_FEATURE_DATA_FORMAT_SUPPORT support = {};
		support.Format = format;

		HRESULT hr = device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support));

		const bool blendable = SUCCEEDED(hr) && (support.Support1 & D3D12_FORMAT_SUPPORT1_BLENDABLE) != 0;

		formatBlendableCache[key] = blendable ? 2 : 1;
	}

	return formatBlendableCache[key] == 2;
}

#pragma endregion

#pragma endregion

}

