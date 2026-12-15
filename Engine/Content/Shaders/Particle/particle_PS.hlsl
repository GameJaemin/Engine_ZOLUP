// 엔진 파티클 가산 PS: 텍스처 칸 0 이 있으면 그 모양으로, 없으면 (1x1 기본 텍스처) 둥근 빛으로 그림. 블렌드는 가산
// 아틀라스면 입자의 칸만 읽음 (SampleParticleTexture). 렌더러 defaultParticle_PS 의 사본에서 시작
#if defined(OUTPUT_GBUFFER) || defined(OUTPUT_COLORID) || defined(OUTPUT_DEPTHONLY) || defined(OUTPUT_ID)
#error "particle_PS: Color 레이아웃만 지원"
#endif

#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_draw.hlsli"
#include "particle.hlsli"


float4 PSMain(ParticlePSInput input) : SV_TARGET
{
    float2 texSize;
    g_Tex[0].GetDimensions(texSize.x, texSize.y);
    const float4 tex = SampleParticleTexture(g_Tex[0], g_SamplerLinearClamp, input.Local, input.Atlas, texSize);
    const float reveal = StreakRevealCoverage(input);

    if (texSize.x > 1.0f || texSize.y > 1.0f)
    {
        return float4(input.Color * tex.rgb * (tex.a * reveal), 1.0f);
    }

    const float dist = length(input.Local);

    float glow = saturate(1.0f - dist);
    glow *= glow;

    return float4(input.Color * (glow * reveal), 1.0f);
}
