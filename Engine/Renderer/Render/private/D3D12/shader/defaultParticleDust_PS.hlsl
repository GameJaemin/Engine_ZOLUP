#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID)
#error "defaultParticleDust_PS: Color 레이아웃만 지원"
#endif

#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_graphics.hlsli"
#include "common/attenuation.hlsli"
#include "common/shadow.hlsli"
#include "common/scenefog.hlsli"


struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 Local : TEXCOORD0;
    float3 Color : TEXCOORD1;
    nointerpolation float3 CenterW : TEXCOORD2;
};


float4 PSMain(PSInput input) : SV_TARGET
{
    const float2 uv = float2(input.Local.x * 0.5f + 0.5f, 0.5f - input.Local.y * 0.5f);
    const float4 tex = g_Tex[0].Sample(g_SamplerLinearClamp, uv);

    float2 texSize;
    g_Tex[0].GetDimensions(texSize.x, texSize.y);

    float3 shape;

    if (texSize.x > 1.0f || texSize.y > 1.0f)
        shape = tex.rgb * tex.a;
    else
    {
        float glow = saturate(1.0f - length(input.Local));
        glow *= glow;
        shape = glow.xxx;
    }

    if (!any(shape))
        return float4(0.0f, 0.0f, 0.0f, 1.0f);


    const float3 P = input.CenterW;

    float3 light = g_LAmb.rgb;

    light += g_LCol.rgb * GlobalShadowPreset(P, 0);

    const uint2 presetMask = PresetLightMask(0);

    [loop]
    for (uint i = 1; i < 64; i++)
    {
        const Light l = g_Lights[i];

        if ((l.l_Type & 0xFF) == 0 || l.l_VolScale <= 0.0f)
            continue;

        float3 L;
        float3 toLight;
        const float atten = LocalLightAtten(l, P, L, toLight);

        if (atten <= 0.0f)
            continue;

        light += l.l_Col * (l.l_VolScale * atten * LocalShadow(i, P, 0, presetMask));
    }


    const float visible = 1.0f - SceneFog(P).a;

    return float4(input.Color * shape * light * visible, 1.0f);
}
