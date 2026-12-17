// 털 아닌 면의 툰 PS (drawProp Fur_Plain_Toon, VS = 기본 월드 VS): 털 툰 (furShellToon_PS) 과 같은 명암 경계 / 그늘 색 / 림 값을 같이 읽어서 털과 한 톤으로 맞춤
//   칸 2 = 털 설정 DtB_Fur (털 드로우와 같은 박스를 꽂을 것), 그중 shade* / rim* / envAmount / specStrength / ambient 만 읽음
//   텍스처 칸은 기본 재질 그대로: 0 베이스 컬러 (sRGB) / 1 노멀 / 2 ORM (R 오클루전, G 거칠기 x obj_Rough, B 금속 x obj_Metal) / 3 이미션
//   노멀맵   = 명암 경계에 넣는 노멀 (경계선이 주름을 따라감)
//   오클루전 = 직접광을 그만큼 그늘 색 쪽으로 밀어 넣음 (틈새는 빛을 받아도 그늘), 환경광에는 화면 AO 와 같이 곱함
//   거칠기   = 계단식 하이라이트의 크기 / 세기 (ToonHighlight), 빛 받는 면에만. 색 = 흰색 (금속이면 베이스 컬러) x specStrength
//   금속     = 디퓨즈를 그만큼 빼고, 환경맵 반사 (거칠기 = 밉) x 베이스 컬러 x specStrength x envAmount 를 더함
//   털끝 역광 / 뭉치별 경계 흔들기는 털 전용이라 없음
// 출력 레이아웃 변형: OUTPUT_COLOR (기본) / OUTPUT_GBUFFER / OUTPUT_DEPTHONLY. GBuffer 는 기본 불투명 PS 와 같은 값을 냄 (디퍼드에서는 툰이 안 됨)
#if defined(OUTPUT_COLORID) || defined(OUTPUT_ID)
#error "plainToon_PS: Color / GBuffer / DepthOnly 레이아웃만 지원"
#endif

#include "common/registers_draw.hlsli"
#include "common/lighting.hlsli"
#include "fur.hlsli"

cbuffer FurCB : OBJECT_CB(2)
{
    FUR_PARAMS
};


struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};


void SampleSurface(PSInput input, out float4 albedo, out float3 worldNormal, out float3 orm, out float3 emission)
{
    const float4 texColor = g_Tex[0].Sample(g_SamplerAnisoWrap, input.uv);
    const float4 normalVal = g_Tex[1].Sample(g_SamplerAnisoWrap, input.uv);

    orm = g_Tex[2].Sample(g_SamplerAnisoWrap, input.uv).rgb;
    emission = g_Tex[3].Sample(g_SamplerAnisoWrap, input.uv).rgb * obj_Emission;

    albedo = texColor * obj_Col;

    worldNormal = NormalMapToWorld(normalVal.xyz, input.normal, input.tangent, UVMirrorSign(input.worldPos, input.uv, input.normal, input.tangent));
}


#if defined(OUTPUT_DEPTHONLY)

void PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0)
{
    const float alpha = g_Tex[0].Sample(g_SamplerAnisoWrap, uv).a * obj_Col.a;
    clip(alpha - obj_AlphaCutoff);
}

#elif defined(OUTPUT_GBUFFER)

struct PSOutput
{
    float4 albedo   : SV_TARGET0;
    float4 normal   : SV_TARGET1;
    float4 orm      : SV_TARGET2;
    float4 emission : SV_TARGET3;
};

PSOutput PSMain(PSInput input)
{
    float4 albedo; float3 worldNormal; float3 orm; float3 emission;
    SampleSurface(input, albedo, worldNormal, orm, emission);

#if defined(ALPHA_CLIP)
    clip(albedo.a - obj_AlphaCutoff);
#endif

    PSOutput o;
    o.albedo   = float4(albedo.rgb, 0.0f);
    o.normal   = float4(worldNormal * 0.5f + 0.5f, 0.0f);
    o.orm      = float4(orm.r, saturate(orm.g * obj_Rough), saturate(orm.b * obj_Metal), (float)obj_ShadowPreset);
    o.emission = float4(emission, 0.0f);
    return o;
}

#else   // OUTPUT_COLOR

#include "toonShade.hlsli"

float4 PSMain(PSInput input) : SV_TARGET
{
    float4 albedo; float3 worldNormal; float3 orm; float3 emission;
    SampleSurface(input, albedo, worldNormal, orm, emission);

#if defined(ALPHA_CLIP)
    clip(albedo.a - obj_AlphaCutoff);
#endif

    const float occlusion = orm.r;
    const float ao = occlusion * ScreenAO(input.position.xy);

    const float rough = clamp(orm.g * obj_Rough, 0.04f, 1.0f);
    const float metal = saturate(orm.b * obj_Metal);

    const float3 V = normalize(g_EyePos - input.worldPos);

    return float4(PlainShadeToon(input.worldPos, worldNormal, V, albedo.rgb, rough, metal, occlusion, ao) + emission, 1.0f);
}

#endif
