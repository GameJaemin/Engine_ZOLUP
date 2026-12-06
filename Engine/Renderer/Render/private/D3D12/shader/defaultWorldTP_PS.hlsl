#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID)
#error "defaultWorldTP_PS: Color 레이아웃만 지원"
#endif


#include "common/registers_draw.hlsli"
#include "common/lighting.hlsli"
#include "common/scenefog.hlsli"


struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};


float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 texColor = g_Tex[0].Sample(g_SamplerAnisoWrap, input.uv);
    const float4 normalVal = g_Tex[1].Sample(g_SamplerAnisoWrap, input.uv);
    const float4 orm = g_Tex[2].Sample(g_SamplerAnisoWrap, input.uv);
    const float3 emission = g_Tex[3].Sample(g_SamplerAnisoWrap, input.uv).rgb * obj_Emission;

    const float4 albedo = texColor * obj_Col;

    const float3 worldNormal = NormalMapToWorld(normalVal.xyz, input.normal, input.tangent, UVMirrorSign(input.worldPos, input.uv, input.normal, input.tangent));

    const float rough = SpecularAA(worldNormal, orm.g * obj_Rough);

    const float3 V = normalize(g_EyePos - input.worldPos);
    const float3 color = ShadeSurface(input.worldPos, worldNormal, V, albedo.rgb, rough, orm.b * obj_Metal, orm.r, input.normal) + emission;

    return float4(ApplyFog(color, input.worldPos), albedo.a);
}
