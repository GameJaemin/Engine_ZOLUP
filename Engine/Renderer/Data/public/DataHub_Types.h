#pragma once

#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include <unordered_map>
#include <string>
#include <string_view>
#include <variant>

#include <DirectXMath.h>

// 데이터허브 내 자료형 정의 (리소스 타입 / 데이터박스)


namespace Hakko::DataHub
{

    #pragma region Typedef

    typedef uint32_t HashedString;


    typedef uint32_t DataBoxID;
    typedef DataBoxID DtBID;


    typedef uint64_t RenderID;

    enum RenderIDType
    {
        RenderIdType_None,          // ActionEdit / Compute 에서 활용
        RenderIdType_Opaque,
        RenderIdType_Translucent,
        RenderIdType_Shadow,
        RenderIdType_Screen,
    };
    

    #pragma region Vertex

    // 정점 타입 (Simple ⊂ Static ⊂ Skinned)
    enum VertexType
    {
        VertexType_Simple = 0,
        VertexType_Static,
        VertexType_Skinned,
    };


    struct VertexSimple
    {
        DirectX::XMFLOAT3 Pos;
    };

    struct VertexStatic : VertexSimple
    {
        DirectX::XMFLOAT2 UV;
        DirectX::XMFLOAT3 Normal;
        DirectX::XMFLOAT3 Tangent;
        DirectX::XMFLOAT4 Color;
    };

    struct VertexSkinned : VertexStatic
    {
        uint16_t BoneIdx[4];
        float BoneWeight[4];
    };

    typedef uint32_t VIndex;

    #define SKIN_BONE_MAX 512


    struct SubMesh
    {
        uint32_t indexStart;
        uint32_t indexCount;
        uint32_t baseVertex;
    };

    typedef uint16_t SubMeshID;

    
    struct Mesh
    {
        VertexType vertexType;

        std::vector<VertexSimple> verticesSimple;
        std::vector<VertexStatic> verticesStatic;
        std::vector<VertexSkinned> verticesSkinned;

        std::vector<VIndex> indices;
        std::vector<SubMesh> subMeshes;     // 비어있으면 전체 서브메쉬 0
        bool isDynamic = false;             // 내용을 자주 덮어쓰는 메쉬 (UpdateDynamicMesh)
        bool isAsync = false;
    };
    
    typedef uint16_t MeshID;

    #pragma endregion


    #pragma region Texture

    // 파일의 압축포맷, 확장자
    enum TextureFileFormat
    {
        TextureFileFormat_None,
        TextureFileFormat_DDS,
    };

    // 텍스처 차원 (v0.1-alpha 변경: 색공간 분리, Diffuse / CubeMap 이 sRGB 로 올려주던 동작 제거)
    enum TextureType
    {
        TextureType_2D,
        TextureType_Cube,       // 2D 6장 묶음 (arraySize 는 6의 배수)
        TextureType_1D,
        TextureType_3D,

        TextureType_Default = TextureType_2D,
        TextureType_Diffuse = TextureType_2D,
        TextureType_CubeMap = TextureType_Cube,
        TextureType_LUT = TextureType_1D,
        TextureType_VolumeMap = TextureType_3D,
    };

    // 파일로드 용, 색공간 해석
    enum TextureColorSpace
    {
        TextureColorSpace_Auto,     // 파일에 적힌 대로
        TextureColorSpace_SRGB,     // 색 (알베도 / 스카이박스 / UI) sRGB 변형이 없는 UNORM 은 RGBA8_SRGB 로
        TextureColorSpace_Linear,   // 데이터 (노멀 / ORM / 마스크)
    };

    // 텍스처의 압축포맷
    enum class TextureReadFormat
    {
        Unknown,

        // 컬러 (비압축)
        R8_UNorm,
        RG8_UNorm,
        RGBA8_UNorm,
        RGBA8_SRGB,
        BGRA8_UNorm,
        BGRA8_SRGB,
        R10G10B10A2_UNorm,
        R11G11B10_Float,
        R16_Float,
        RG16_Float,
        RGBA16_Float,
        R32_Float,
        RG32_Float,
        RGBA32_Float,
        R16_UNorm,
        RG16_UNorm,
        RGBA16_UNorm,
        RG8_SNorm,
        RGBA8_SNorm,
        RG16_SNorm,
        R8_UInt,                // 정수 (피킹 id / 마스크), 블렌드 / 필터링 불가
        R16_UInt,
        R32_UInt,
        RGB9E5_SharedExp,       // HDR 읽기 전용 (RT / Compute 불가)

        // 블록 압축 (파일 텍스처용)
        BC1_UNorm,  BC1_SRGB,
        BC2_UNorm,  BC2_SRGB,
        BC3_UNorm,  BC3_SRGB,
        BC4_UNorm,  BC4_SNorm,
        BC5_UNorm,  BC5_SNorm,
        BC6H_UF16,  BC6H_SF16,
        BC7_UNorm,  BC7_SRGB,

        // 깊이/스텐실
        D16_UNorm,
        D24_UNorm_S8_UInt,
        D32_Float,
        D32_Float_S8X24_UInt,
    };

    struct TextureData {
        TextureReadFormat format;
        TextureType textureType;
        uint32_t width = 1;
        uint32_t height = 1;
        uint32_t depth = 1;
        uint32_t mipLevels = 1;
        uint32_t arraySize = 1;
    };

    struct SubresourceData {
        size_t offset;
        uint32_t rowPitch;
        uint32_t slicePitch;
    };

    enum TextureUsage
    {
        TextureUsage_ReadOnly,
        TextureUsage_RT,
        TextureUsage_DS,
        TextureUsage_Compute,
    };


    struct TextureClearValue
    {
        float color[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        float depth = 1.0f;
        uint8_t stencil = 0;
    };

    struct Texture {
        TextureData data;
        std::vector<SubresourceData> subresources;
        std::vector<std::byte> rawData;
        TextureUsage usage = TextureUsage_ReadOnly;
        TextureClearValue clearValue;
        bool isDynamic = false;     // 내용을 자주 덮어쓰는 텍스처 (UpdateDynamicTexture). ReadOnly 용도 + 밉 1 단계만
        bool isAsync = false;
    };

    typedef uint16_t TexID;

    #pragma endregion


    #pragma region Shader

    enum ShaderType
    {
        ShaderType_VS,
        ShaderType_PS,
        
        ShaderType_CS,
    };

	typedef std::pair<std::wstring, ShaderType> ShaderInfo;

    typedef uint32_t ShaderID;

    #pragma endregion


    #pragma region ComputeBuffer

    struct ComputeBuffer
    {
        uint32_t stride = 0;
        uint32_t count = 0;
        std::vector<uint8_t> data;
        bool isAsync = false;
        bool isDynamic = false;     // 내용을 자주 덮어쓰는 컴퓨트 버퍼 (UpdateDynamicComputeBuffer). 덮어쓰면 컴퓨트가 써둔 내용은 사라짐
    };
    typedef ComputeBuffer CSBuffer;

    typedef uint16_t CSBufferID;


    struct CSMeshLinkData
    {
        MeshID linkMeshId;

        CSBufferID csBufferId;
        std::vector<VIndex> indices;
        std::vector<SubMesh> subMeshes;
    };

    #pragma endregion


    #pragma region Prop

    // (RTB)Action.depthOpt = ForceDepthRead 설정 시 쓰기 강제 꺼짐
    // DS 없는 출력 시 무시
    enum DrawProp_DepthUsage
    {
        DrawProp_DepthUsage_Opaque,         // 깊이 LESS_EQUAL / 쓰기 있음 (기본값)
        DrawProp_DepthUsage_Translucent,    // 깊이 LESS_EQUAL / 쓰기 없음
        DrawProp_DepthUsage_Screen,         // 깊이 테스트 / 쓰기 모두 끔
        DrawProp_DepthUsage_Background,     // 깊이 LESS_EQUAL / 쓰기 없음
        DrawProp_DepthUsage_Equal,          // 깊이 EQUAL / 쓰기 없음
        DrawProp_DepthUsage_Always,         // 깊이 ALWAYS / 쓰기 있음
    };

    enum DrawProp_CullType
    {
        DrawProp_CullType_Back,
        DrawProp_CullType_Front,
        DrawProp_CullType_None,
    };

    // RT 없는 출력 시 무시
    enum DrawProp_BlendType
    {
        DrawProp_BlendType_None,
        DrawProp_BlendType_AlphaClip,   // RenderID 정렬 키의 플래그도 같이 켜세요 (정렬 힌트)
        DrawProp_BlendType_Alpha,
        DrawProp_BlendType_Addtive,
        DrawProp_BlendType_Multiply,
    };

    enum DrawProp_FillType
    {
        DrawProp_FillType_Solid,
        DrawProp_FillType_Wireframe,
    };

    enum DrawProp_DepthBias
    {
        DrawProp_DepthBias_None,
        DrawProp_DepthBias_ShadowCaster,
        DrawProp_DepthBias_Decal,
    };

    #define DEPTHBIAS_SHADOWCASTER_BIAS 1000
    #define DEPTHBIAS_SHADOWCASTER_SLOPE 1.5f
    #define DEPTHBIAS_SHADOWCASTER_CLAMP 0.0f
    #define DEPTHBIAS_DECAL_BIAS -1000
    #define DEPTHBIAS_DECAL_SLOPE -1.0f
    #define DEPTHBIAS_DECAL_CLAMP 0.0f

    // 미구현
    struct DrawProp_StencilOption
    {
        bool useStencil;
    };

    enum DrawProp_Topology
    {
        DrawProp_Topology_TriangleList,
        DrawProp_Topology_TriangleStrip,
        DrawProp_Topology_LineList,
        DrawProp_Topology_LineStrip,
        DrawProp_Topology_PointList,
    };

    struct DrawProp
    {
        DrawProp_DepthUsage depthUsage;
        DrawProp_CullType cullType;
        DrawProp_BlendType blendType;
        DrawProp_FillType fillType;
        DrawProp_DepthBias depthBias;
        DrawProp_StencilOption stecilOpt;
        DrawProp_Topology topology;

        VertexType vertexType = VertexType_Static;   // 기본값 Static
        ShaderID VSId;
        ShaderID PSId;
    };

    typedef uint16_t DrawPropID;


    // customizable (< 256)
    #define TEXPROP_SLOT_COUNT 8

    struct TextureProp
    {
        TexID texId[TEXPROP_SLOT_COUNT] = {0};
        uint16_t texMipLevels[TEXPROP_SLOT_COUNT] = {0};
    };
    typedef TextureProp TexProp;

    typedef uint16_t TexPropID;

    #pragma endregion

    #pragma endregion



    #pragma region Report

    enum HubReportKind
    {
        HubReport_Contract,
        HubReport_Limit,
        HubReport_Load,
        HubReport_Internal,
    };

    struct HubReport
    {
        HubReportKind kind;
        const wchar_t* msg;
    };

    constexpr size_t HUB_REPORT_MAX = 256;
    extern std::vector<HubReport> HubReportList;

    namespace Internal
    {
        void PushHubReport(HubReportKind kind, const wchar_t* msg);
    }


    enum RenderReportKind
    {
        RenderReport_Invariant,
        RenderReport_Contract,
        RenderReport_Limit,
        RenderReport_Init,
    };

    struct RenderReport
    {
        RenderReportKind kind;
        const wchar_t* msg;
    };

    extern std::vector<RenderReport> RenderReportList;

    #pragma endregion

    

    #pragma region DataBox

    struct DataBox
    {
    protected:
        DataBox() = default;
    };
    typedef DataBox DtB;

    enum DataBoxType
    {
        DataBoxType_None = 0,
        DataBoxType_CSBuffer = 1,               // 드로우 데이터 칸에 컴퓨트 버퍼 (id = CSBufferID, 구조버퍼로 바인딩), 프로바이더 없음. 셰이더에선 그 칸 번호로 DRAW_BUFFER(k)
        DataBoxType_DataBox_RenderCondition = 2,
        DataBoxType_DataBox_RenderLight = 3,
        DataBoxType_DataBox_RenderShadowPreset = 4,
        DataBoxType_DataBox_RenderShadowView = 5,
        DataBoxType_DataBox_RenderEditCustom = 6,
        DataBoxType_DataBox_Render3DGeneral = 7,
        DataBoxType_DataBox_Render3DOptional = 8,
        DataBoxType_DataBox_Render2DScreen = 9,
        DataBoxType_DataBox_RenderPickId = 10,
        DataBoxType_DataBox_RenderDebugColor = 11,
        DataBoxType_DataBox_Render2DScreenInstance = 12,

        DataBoxType_CustomizableBegin = 13,

        DataBoxType_DtB_Condition = DataBoxType_DataBox_RenderCondition,
        DataBoxType_DtB_Light = DataBoxType_DataBox_RenderLight,
        DataBoxType_DtB_ShadowPreset = DataBoxType_DataBox_RenderShadowPreset,
        DataBoxType_DtB_ShadowView = DataBoxType_DataBox_RenderShadowView,
        DataBoxType_DtB_EditCustom = DataBoxType_DataBox_RenderEditCustom,
        DataBoxType_DtB_3DGeneral = DataBoxType_DataBox_Render3DGeneral,
        DataBoxType_DtB_3DOptional = DataBoxType_DataBox_Render3DOptional,
        DataBoxType_DtB_2DScreen = DataBoxType_DataBox_Render2DScreen,
        DataBoxType_DtB_PickId = DataBoxType_DataBox_RenderPickId,
        DataBoxType_DtB_DebugColor = DataBoxType_DataBox_RenderDebugColor,
        DataBoxType_DtB_2DScreenInstance = DataBoxType_DataBox_Render2DScreenInstance,
    };

    typedef uint32_t DataBoxTID;
    typedef DataBoxTID DtBTID;


    // 렌더러용 커스텀 베이스 (DataBoxCustomizer를 이용하세요)
    struct alignas(256) DataBox_Custom : public DataBox
    {
    protected:
        DataBox_Custom() = default;
    };
    typedef DataBox_Custom DtB_Custom;


    #pragma region RenderData

    
    // 특수화된 데이터 (커스터마이즈 불가)
    #pragma region ConditionData

    #define RENDER_BUILTIN_CSM_MAX 4

    struct alignas(256) DataBox_RenderCondition : DataBox
    {
        DirectX::XMMATRIX camera_View;
        DirectX::XMMATRIX camera_Proj;
        DirectX::XMMATRIX camera_ViewProj;
        DirectX::XMFLOAT3 camera_EyePos;
        float global_TotalTime;
        DirectX::XMFLOAT4 global_LightAmbient;
        DirectX::XMFLOAT4 global_LightColor;
        DirectX::XMFLOAT3 global_LightDirection;
        float global_EnvIntensity = 1.0f;       // 환경광 (IBL) 배율
        DirectX::XMFLOAT4 global_EnvRotation = { 0.0f, 1.0f, 0.0f, 1.0f };     // 환경맵 Y축 회전의 sin / cos (xy = IBL, zw = 배경 큐브). 세터: SetLayerEnv / SetLayerBackground
        DirectX::XMMATRIX global_LightViewProj[RENDER_BUILTIN_CSM_MAX];     // 전역조명 캐스케이드별 뷰프로젝션 (하나만 쓰면 [0])
        DirectX::XMFLOAT4 global_LightCascadeSplit;                         // 캐스케이드 i 가 덮는 뷰 깊이의 끝 (안 쓰는 칸 0)
        DirectX::XMFLOAT4 global_LightCascadeTile[RENDER_BUILTIN_CSM_MAX];  // 섀도우 아틀라스 타일 (xy = uv 스케일, zw = uv 오프셋)

        // 높이 포그 (빌트인 Fog 액션 + 반투명 셰이더가 읽음), 위쪽은 월드 +Y
        DirectX::XMFLOAT3 fog_Color = { 0.0f, 0.0f, 0.0f };
        float fog_Density = 0.0f;                   // 기준 높이에서의 밀도, 0 = 포그 없음
        float fog_HeightFalloff = 0.2f;             // 높이에 따라 옅어지는 정도 (클수록 바닥에 깔림)
        float fog_BaseHeight = 0.0f;                // 기준 높이
        float fog_StartDistance = 0.0f;             // 이 거리까지는 포그 없음
        float fog_CutoffDistance = 0.0f;            // 이 거리 너머는 포그 없음 (배경 제외용), 0 = 끝없음
        DirectX::XMFLOAT3 fog_InscatterColor = { 0.0f, 0.0f, 0.0f };   // 전역조명 쪽을 볼 때 더해지는 색
        float fog_InscatterExponent = 4.0f;         // 클수록 조명 방향 근처에만 몰림
        float fog_InscatterStartDistance = 0.0f;
        float fog_MaxOpacity = 1.0f;                // 포그가 덮는 최대치

        // 볼륨 포그 (조명 / 그림자를 받는 안개), 밀도 / 높이는 위 높이 포그 값을 같이 씀
        float fog_VolumeDistance = 0.0f;            // 카메라 앞 이 거리까지 볼륨 포그 (그 너머는 높이 포그), 0 = 볼륨 포그 없음
        float fog_VolumeAnisotropy = 0.3f;          // 빛을 마주 볼 때 더 밝아지는 정도 (-1 ~ 1, 0 = 방향 무관)
        DirectX::XMFLOAT3 fog_VolumeAlbedo = { 1.0f, 1.0f, 1.0f };     // 안개가 조명을 튕길 때의 색
        float fog_VolumeIntensity = 1.0f;           // 조명을 받아 밝아지는 정도 (빛줄기 세기)
    };
    typedef DataBox_RenderCondition RenderCondition, DtB_Condition;


    struct DataBox_RenderLight : DataBox
    {
        uint8_t type;                   // 0: None / 1: Directional / 2: Point / 3: Spot
        uint8_t falloffType;            // 거리 감쇠 방식 (Point, Spot) 0: 범위 창 (falloff 지수) / 1: 거리 제곱 반비례 (범위 끝은 창으로 마무리)
        uint8_t _[2];                   // 셰이더에선 위 넷이 uint 하나 (아래 8비트 = type, 그 위 8비트 = falloffType)
        DirectX::XMFLOAT3 position;     // 위치 (Point, Spot)
        
        float range;                    // 최대 거리 (Point, Spot)
        DirectX::XMFLOAT3 color;        // 색상        
        DirectX::XMFLOAT3 direction;    // 빛이 향하는 방향 (Directional, Spot)
        float spotAngle;                // 원뿔 각도 (Spot)
        float spotInnerAngle = 0.0f;    // 안쪽 원뿔 각도 (Spot), 이 안은 최대 밝기. 0 = 가장자리만 좁게 번짐
        float falloff = 2.0f;           // 범위 창의 지수 (falloffType 0), 클수록 빛이 조명 근처에 몰림
        float specularScale = 1.0f;     // 스페큘러 (하이라이트) 배율, 1 = 그대로 / 0 = 디퓨즈만
        float volumetricScale = 1.0f;   // 볼류메트릭 산란 배율 (볼륨 포그 / 먼지 파티클이 이 조명을 받는 정도), 0 = 안 받음

        float sourceRadius = 0.0f;      // 광원 반지름 (Point, Spot), 하이라이트가 그 크기의 구로 비침. 0 = 점
        float sourceLength = 0.0f;      // 광원 길이 (Point), direction 축으로 늘어난 막대. 0 = 구 / 점
        float _1[2];
    };
    typedef DataBox_RenderLight DtB_Light;

    extern std::vector<DataBox_RenderLight> RenderLightList;
    extern std::vector<DataBoxID> blankedLightIdList;


    // 그림자 프리셋! 물체가 받는 그림자 맵을 리스트업
    // 레이어의 프리셋 칸에 꽂아서 쓰고 (RTB_SetShadowPreset), 
    // 물체에서 그 칸 번호를 참조 (shadowPreset)
    // 타일은 레이어 localShadowTexId 아틀라스 기준, 그림자는 뷰포트 두고 직접 잘라 그리셔야 해요
    // 조명 계산이랑은 별개입니다, 순수 그림자용! ...자세한 규칙은 가이드로
    #define RENDER_SHADOW_PRESET_LOCAL_MAX 8

    struct ShadowPreset_Entry
    {
        DirectX::XMMATRIX lightViewProj;
        DirectX::XMFLOAT4 shadowTile;   // 섀도우 아틀라스 타일 (xy = uv 스케일, zw = uv 오프셋), 스케일 0 = 그림자 없음
        uint32_t lightSlot;
        uint32_t type;                  // 0: 한 장 / 1: 점광원 6면 (lightViewProj 는 6면 공용, shadowTile 은 0번 면이고 나머지는 타일 번호 순, 위치는 조명칸 lightSlot 에서)
        uint32_t _[2];
    };

    struct DataBox_RenderShadowPreset : DataBox
    {
        ShadowPreset_Entry locals[RENDER_SHADOW_PRESET_LOCAL_MAX];
        ShadowPreset_Entry global;
    };
    typedef DataBox_RenderShadowPreset DtB_ShadowPreset;

    extern std::vector<DataBox_RenderShadowPreset> RenderShadowPresetList;
    extern std::vector<DataBoxID> blankedShadowPresetIdList;

    #pragma endregion


    // 빌트인 파이프라인이랑 쓰기 좋은 기본제공 데이터타입
    #pragma region BuiltinData

    struct alignas(256) DataBox_Render3DGeneral : DataBox_Custom
    {
        DirectX::XMMATRIX worldMat;
        DirectX::XMFLOAT4 blendColor;
        float roughness;
        float metalic;
        float alphaCutoff = 0.5f;
        float emissionScale = 1.0f;     // 이미션 텍스처에 곱하는 배율
        uint32_t affectLights[8];
        uint32_t shadowPreset;      // 레이어의 그림자 프리셋 칸 번호, 0 = 레이어 기본 프리셋
    };
    typedef DataBox_Render3DGeneral DtB_3DGeneral;

    struct alignas(256) DataBox_Render3DOptional : DataBox_Custom
    {
        DirectX::XMMATRIX boneTransforms[SKIN_BONE_MAX];
    };
    typedef DataBox_Render3DOptional DtB_3DOptional;


    // 스크린 쿼드 사용, rect 는 뷰포트 안의 픽셀 (x, y, 너비, 높이), 원점 좌상단 / uvRect 는 텍스처 비율 (u, v, 너비, 높이)
    struct alignas(256) DataBox_Render2DScreen : DataBox_Custom
    {
        DirectX::XMFLOAT4 rect;
        DirectX::XMFLOAT4 uvRect;
        DirectX::XMFLOAT2 pivot;        // 회전 중심 (rect 내부 비율)
        float rotation;                 // 라디안, 시계 방향
        float _;
        DirectX::XMFLOAT4 blendColor;
        DirectX::XMFLOAT4 clipRect;     // rect 와 같은 단위, 너비 / 높이가 0 이면 자르지 않음
    };
    typedef DataBox_Render2DScreen DtB_2DScreen;


    // 스크린 인스턴싱용 (구조버퍼 타입): 박스 한 칸 = 인스턴스 배열, 요청의 instanceCount 개만 읽힘
    // 요청 데이터 칸 0 (DataBox_Render2DScreen) 이 묶음 전체의 자리 / 회전 / 자르기 / 색, 여기는 그 안에서의 인스턴스별 값
    #define RENDER_SCREEN_INSTANCE_MAX 1024
    #define RENDER_SCREEN_INSTANCE_COUNT_SLOT 2      // 스크린 요청의 인스턴스 수가 지나가는 데이터 칸 (타입 없는 칸)

    struct Screen_Instance
    {
        DirectX::XMFLOAT4 rect;         // 요청 rect 의 좌상단 기준 픽셀 (x, y, 너비, 높이)
        DirectX::XMFLOAT4 uvRect;
        DirectX::XMFLOAT4 blendColor;   // 요청 blendColor 에 곱해짐
    };

    struct alignas(256) DataBox_Render2DScreenInstance : DataBox_Custom
    {
        Screen_Instance instances[RENDER_SCREEN_INSTANCE_MAX];
    };
    typedef DataBox_Render2DScreenInstance DtB_2DScreenInstance;


    // 섀도우 패스가 그리는 용도의 조명행렬, 읽는 쪽 (OPQ 등) 은 레이어 전역 컨디션 / 그림자 프리셋으로
    struct alignas(256) DataBox_RenderShadowView : DataBox_Custom
    {
        DirectX::XMMATRIX viewProj;
    };
    typedef DataBox_RenderShadowView DtB_ShadowView;


    #define RENDER_EDIT_CUSTOM_VALUE_MAX 64

    // Edit 액션 공용 데이터 및 타입 기본값
    // 칸의 의미는 셰이더가 알아서 정함! 셰이더의 ACTION_DATA_CB 배치 순서대로 채워 넣기 (정수도 float 칸에 숫자로)
    struct alignas(256) DataBox_RenderEditCustom : DataBox_Custom
    {
        float values[RENDER_EDIT_CUSTOM_VALUE_MAX];
    };
    typedef DataBox_RenderEditCustom DtB_EditCustom;


    // 피킹용 물체 id: 피킹 액션이 id 텍스처에 그대로 씀, 0 = 없음 (아무것도 안 그려진 픽셀과 같은 값)
    // 기본 제공 Default_Pick drawProp (Default_Pick_PS) 이 요청의 데이터 칸 2 에서 읽음
    struct alignas(256) DataBox_RenderPickId : DataBox_Custom
    {
        uint32_t pickId;
    };
    typedef DataBox_RenderPickId DtB_PickId;


    // 디버그 그리기용 색: 디버그 액션에 보내는 요청의 데이터 칸 2, 박스 하나를 여러 요청이 같이 써도 됨
    // 기본 제공 Default_Debug_Line / Default_Debug_Wire drawProp (Default_Debug_PS) 이 읽음, 알파는 블렌드 없는 drawProp 이면 1 로
    struct alignas(256) DataBox_RenderDebugColor : DataBox_Custom
    {
        DirectX::XMFLOAT4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
    };
    typedef DataBox_RenderDebugColor DtB_DebugColor;

    #pragma endregion

    #pragma endregion

    #pragma endregion

}
