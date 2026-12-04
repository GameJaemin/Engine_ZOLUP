// 그래픽스 / 컴퓨트 공용: 두 루트 시그니처에서 자리가 같은 것 (defaultRenderRootSig, computeRootSig / D3D12Renderer_ResCtrl.cpp)
// 직접 include 하지 않고 registers_draw.hlsli / registers_edit.hlsli (그래픽스, registers_graphics.hlsli 경유) 나 registers_compute.hlsli (컴퓨트) 를 통해서 들어옴
// 이것만 쓰는 기능 헤더 (fog.hlsli / depth.hlsli 등) 는 양쪽 셰이더에서 다 쓸 수 있음
#ifndef REGISTERS_COMMON_HLSLI
#define REGISTERS_COMMON_HLSLI

// =====================================================================
// b, space0 : 레이어 고정칸
// =====================================================================
cbuffer ConditionCB : register(b0, space0)
{
    matrix g_V;
    matrix g_P;
    matrix g_VP;
    float3 g_EyePos;
    float  g_Time;
    float4 g_LAmb;
    float4 g_LCol;
    float3 g_LDir;      // 빛이 진행하는 방향 (빛 -> 표면). 셰이더에서 뒤집어서 L = -g_LDir 로 씀
    float  g_EnvIntensity;  // 환경광 (IBL) 배율
    float4 g_EnvRotation;   // 환경맵 Y축 회전의 sin / cos (xy = IBL: lighting.hlsli 의 EnvDirection, zw = 배경 큐브: 스카이박스)
    matrix g_LVP[4];    // 전역조명 캐스케이드별 뷰프로젝션 (RENDER_BUILTIN_CSM_MAX, 하나만 쓰면 [0])
    float4 g_LSplit;    // 캐스케이드 i 가 덮는 뷰 깊이의 끝
    float4 g_LTile[4];  // 섀도우 아틀라스 타일 (xy = uv 스케일, zw = uv 오프셋)

    // 높이 포그 (읽는 함수는 fog.hlsli), 밀도 0 = 포그 없음
    float3 g_FogColor;
    float  g_FogDensity;
    float  g_FogHeightFalloff;
    float  g_FogBaseHeight;
    float  g_FogStartDist;
    float  g_FogCutoffDist;         // 0 = 끝없음
    float3 g_FogInscatterColor;     // 전역조명 쪽을 볼 때 더해지는 색
    float  g_FogInscatterExp;
    float  g_FogInscatterStartDist;
    float  g_FogMaxOpacity;

    // 볼륨 포그 (읽는 함수는 volumefog.hlsli / scenefog.hlsli), 거리 0 = 볼륨 포그 없음
    float  g_FogVolumeDist;         // 카메라 앞 이 거리까지 격자가 덮음
    float  g_FogVolumeAniso;        // 빛을 마주 볼 때 더 밝아지는 정도 (-1 ~ 1)
    float3 g_FogVolumeAlbedo;       // 안개가 조명을 튕길 때의 색
    float  g_FogVolumeIntensity;    // 조명을 받아 밝아지는 정도
};

struct Light
{
    uint   l_Type;      // 아래 8비트 = 종류 (0: None, 1: Directional, 2: Point, 3: Spot), 그 위 8비트 = 거리 감쇠 방식 (0: 범위 창, 1: 거리 제곱 반비례)
    float3 l_Pos;
    float  l_Range;
    float3 l_Col;
    float3 l_Dir;
    float  l_Angle;
    float  l_InnerAngle;    // 안쪽 원뿔 각도 (Spot), 0 = 가장자리만 좁게 번짐
    float  l_Falloff;       // 범위 창의 지수
    float  l_SpecScale;     // 스페큘러 배율 (1 = 그대로)
    float  l_VolScale;      // 볼류메트릭 산란 배율 (볼륨 포그 / 먼지 파티클이 읽음, 0 = 안 받음)
    float  l_SrcRadius;     // 광원 반지름 (Point, Spot), 0 = 점
    float  l_SrcLength;     // 광원 길이 (Point, l_Dir 축), 0 = 구 / 점
    float2 l_Pad;
};

cbuffer LightCB : register(b1, space0)
{
    Light g_Lights[64];
};

// =====================================================================
// b, space1 / space2 : 레이어 데이터 / 액션 데이터 (내용은 사용 측 정의 -> 자리만 매크로로)
// 예) cbuffer MyLayerCB : LAYER_DATA_CB { ... };
// =====================================================================
#define LAYER_DATA_CB   register(b0, space1)
#define ACTION_DATA_CB  register(b0, space2)

// =====================================================================
// t8, space4 : 레이어 그림자 프리셋 버퍼 (섀도우맵 텍스처는 여기 없음: 그래픽스는 레이어 텍스처 칸, 컴퓨트는 읽기 텍스처 칸으로 받음)
// =====================================================================
// 레이어 그림자 프리셋 (DataBox_RenderShadowPreset x SHADOW_PRESET_MAX): 프리셋 p 의 칸 k = g_ShadowPresets[p * SHADOW_PRESET_ENTRY_MAX + k]
// 칸 0 ~ 7: 조명칸 lightSlot 의 그림자 (lightSlot 0 = 안 쓰는 칸) / 칸 SHADOW_PRESET_GLOBAL: 전역조명용 (lightSlot 이 0 이 아니면 캐스케이드 대신)
// 타일은 g_ShadowLocal 기준, 스케일 0 = 그림자 없음. 읽는 함수는 lighting.hlsli
#define SHADOW_PRESET_MAX       16
#define SHADOW_PRESET_LOCAL_MAX 8
#define SHADOW_PRESET_GLOBAL    8
#define SHADOW_PRESET_ENTRY_MAX 9

struct ShadowPresetEntry
{
    matrix vp;
    float4 tile;
    uint   lightSlot;
    uint   type;        // 0: 한 장 / 1: 점광원 6면 (vp = 6면 공용 프로젝션, tile = 0번 면 타일)
    uint2  pad;
};

StructuredBuffer<ShadowPresetEntry> g_ShadowPresets : register(t8, space4);
// t9, space4 : 자율 구조버퍼 칸. 루트 시그니처에 자리만 뚫어둠 (아직 아무것도 안 묶이니 선언해서 읽지 말 것)

// =====================================================================
// s : 정적 샘플러
// =====================================================================
SamplerState           g_SamplerAnisoWrap   : register(s0);
SamplerState           g_SamplerLinearClamp : register(s1);
SamplerState           g_SamplerPointClamp  : register(s2);
SamplerState           g_SamplerLinearWrap  : register(s3);
SamplerState           g_SamplerPointWrap   : register(s4);
SamplerComparisonState g_SamplerShadow      : register(s5);
SamplerState           g_SamplerAnisoClamp  : register(s6);

#endif
