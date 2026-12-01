#ifndef FOG_HLSLI
#define FOG_HLSLI

#include "registers_common.hlsli"

float FogDensityAt(float height)
{
    return g_FogDensity * exp(clamp(-g_FogHeightFalloff * (height - g_FogBaseHeight), -80.0f, 80.0f));
}

float4 HeightFogFrom(float3 worldPos, float startDist)
{
    if (g_FogDensity <= 0.0f)
        return 0.0f.xxxx;

    const float3 toPos = worldPos - g_EyePos;
    const float dist = length(toPos);

    if (dist <= startDist || (g_FogCutoffDist > 0.0f && dist > g_FogCutoffDist))
        return 0.0f.xxxx;

    const float startRatio = startDist / dist;
    const float rayLen = dist - startDist;
    const float originY = g_EyePos.y + toPos.y * startRatio;
    const float deltaY = toPos.y * (1.0f - startRatio);

    const float originDensity = FogDensityAt(originY);
    const float t = clamp(g_FogHeightFalloff * deltaY, -80.0f, 80.0f);
    const float slope = abs(t) > 1e-3f ? (1.0f - exp(-t)) / t : 1.0f - 0.5f * t;
    const float thickness = originDensity * slope;

    const float amount = min(1.0f - exp(-thickness * rayLen), g_FogMaxOpacity);

    if (amount <= 0.0f)
        return 0.0f.xxxx;

    const float sunAmount = pow(saturate(dot(toPos / dist, normalize(-g_LDir))), max(g_FogInscatterExp, 1e-3f));
    const float sunLen = max(rayLen - g_FogInscatterStartDist, 0.0f);
    const float sunFog = min(1.0f - exp(-thickness * sunLen), g_FogMaxOpacity);

    const float3 color = g_FogColor + g_FogInscatterColor * (sunAmount * sunFog / amount);

    return float4(color, amount);
}

float4 HeightFog(float3 worldPos)
{
    return HeightFogFrom(worldPos, g_FogStartDist);
}

#endif
