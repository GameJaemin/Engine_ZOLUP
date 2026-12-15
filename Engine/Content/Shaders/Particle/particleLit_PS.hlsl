// 엔진 파티클 Lit PS: 모양은 가산 PS 와 같고, 색에 입자 중심이 받은 빛 (주변광, 전역광 그림자, 로컬광, 안개) 을 곱함. 블렌드는 가산
// 렌더러 defaultParticleDust_PS 의 사본. 조명, 그림자, 안개는 렌더러 공용 파일을 그대로 include 함
#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID)
#error "particleLit_PS: Color 레이아웃만 지원"
#endif

#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_draw.hlsli"
#include "common/attenuation.hlsli"
#include "common/shadow.hlsli"
#include "common/scenefog.hlsli"
#include "particle.hlsli"


float4 PSMain(ParticlePSInput input) : SV_TARGET
{
    float2 texSize;
    g_Tex[0].GetDimensions(texSize.x, texSize.y);
    const float4 tex = SampleParticleTexture(g_Tex[0], g_SamplerLinearClamp, input.Local, input.Atlas, texSize);

    float3 shape;

    if (texSize.x > 1.0f || texSize.y > 1.0f)
        shape = tex.rgb * tex.a;
    else
    {
        float glow = saturate(1.0f - length(input.Local));
        glow *= glow;
        shape = glow.xxx;
    }

    shape *= StreakRevealCoverage(input);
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
