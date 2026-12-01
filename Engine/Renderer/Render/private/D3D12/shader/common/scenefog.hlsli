#ifndef SCENEFOG_HLSLI
#define SCENEFOG_HLSLI

#include "registers_graphics.hlsli"
#include "fog.hlsli"
#include "volumefog.hlsli"

float4 SampleVolumeFog(float3 worldPos, float viewZ)
{
    float3 gridSize;
    g_LayerVolume.GetDimensions(gridSize.x, gridSize.y, gridSize.z);

    const float4 clipPos = mul(float4(worldPos, 1.0f), g_VP);
    const float2 uv = clipPos.xy / clipPos.w * float2(0.5f, -0.5f) + 0.5f;

    const float slice = VolumeViewZToSlice(viewZ) * gridSize.z;
    const float4 value = g_LayerVolume.SampleLevel(g_SamplerLinearClamp, float3(uv, (slice - 0.5f) / gridSize.z), 0.0f);

    return lerp(float4(0.0f, 0.0f, 0.0f, 1.0f), value, saturate(slice));
}

float4 SceneFog(float3 worldPos)
{
    if (g_FogVolumeDist <= 0.0f)
        return HeightFog(worldPos);

    if (g_FogDensity <= 0.0f)
        return 0.0f.xxxx;

    const float dist = length(worldPos - g_EyePos);

    const float viewZ = mul(float4(worldPos, 1.0f), g_V).z;
    float4 volume = SampleVolumeFog(worldPos, viewZ);
    volume.a = max(volume.a, 1.0f - g_FogMaxOpacity);

    const float farDist = VolumeFarZ() * dist / max(viewZ, 1e-4f);
    const float4 beyond = HeightFogFrom(worldPos, max(g_FogStartDist, farDist));

    const float amount = 1.0f - (1.0f - beyond.a) * volume.a;

    if (amount <= 1e-5f)
        return 0.0f.xxxx;

    return float4((beyond.rgb * beyond.a * volume.a + volume.rgb) / amount, amount);
}

float3 ApplyFog(float3 color, float3 worldPos)
{
    const float4 fog = SceneFog(worldPos);

    return lerp(color, fog.rgb, fog.a);
}

#endif
