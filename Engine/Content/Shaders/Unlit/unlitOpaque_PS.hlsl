// 언릿 뷰 모드의 불투명 PS: 기본 색 + 발광을 그대로 낸다. 알파는 레이어 합성에 쓰이므로 1 로 낸다
// 출력 레이아웃 변형: OUTPUT_COLOR (기본) / OUTPUT_GBUFFER / OUTPUT_DEPTHONLY
#if defined(OUTPUT_COLORID) || defined(OUTPUT_ID)
#error "unlitOpaque_PS: Color / GBuffer / DepthOnly 레이아웃만 지원"
#endif

#include "unlit.hlsli"


#if defined(OUTPUT_DEPTHONLY)

void PSMain(float4 position : SV_POSITION, float2 uv : TEXCOORD0)
{
    const float alpha = g_Tex[0].Sample(g_SamplerAnisoWrap, uv).a * obj_Col.a;
    clip(alpha - obj_AlphaCutoff);
}

#elif defined(OUTPUT_GBUFFER)

// 디퍼드는 조명 패스가 렌더러 쪽이라 언릿이 되지 않는다. 기본 색은 albedo 칸, 발광은 emission 칸에 그대로 넣는다
struct PSOutput
{
    float4 albedo   : SV_TARGET0;
    float4 normal   : SV_TARGET1;
    float4 orm      : SV_TARGET2;
    float4 emission : SV_TARGET3;
};

PSOutput PSMain(PSInput input)
{
    float4 albedo; float3 emission;
    SampleUnlitSurface(input.uv, albedo, emission);

#if defined(ALPHA_CLIP)
    clip(albedo.a - obj_AlphaCutoff);
#endif

    PSOutput o;
    o.albedo   = float4(albedo.rgb, 0.0f);
    o.normal   = float4(normalize(input.normal) * 0.5f + 0.5f, 0.0f);
    o.orm      = float4(1.0f, 1.0f, 0.0f, 0.0f);
    o.emission = float4(emission, 0.0f);
    return o;
}

#else   // OUTPUT_COLOR

float4 PSMain(PSInput input) : SV_TARGET
{
    float4 albedo; float3 emission;
    SampleUnlitSurface(input.uv, albedo, emission);

#if defined(ALPHA_CLIP)
    clip(albedo.a - obj_AlphaCutoff);
#endif

    return float4(albedo.rgb + emission, 1.0f);
}

#endif
