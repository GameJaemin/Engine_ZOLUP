#ifndef VOLUMEFOG_HLSLI
#define VOLUMEFOG_HLSLI

#include "registers_common.hlsli"

float VolumeNearZ()
{
    return -g_P[3][2] / g_P[2][2];
}

float VolumeFarZ()
{
    return max(g_FogVolumeDist, VolumeNearZ() + 1e-3f);
}

float VolumeSliceToViewZ(float slice01)
{
    const float nearZ = VolumeNearZ();

    return nearZ + (VolumeFarZ() - nearZ) * slice01 * slice01;
}

float VolumeViewZToSlice(float viewZ)
{
    const float nearZ = VolumeNearZ();

    return sqrt(saturate((viewZ - nearZ) / (VolumeFarZ() - nearZ)));
}

float3 VolumeViewPosition(float2 uv, float viewZ)
{
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);

    return float3(ndc.x * viewZ / g_P[0][0], ndc.y * viewZ / g_P[1][1], viewZ);
}

float3 VolumeWorldPosition(float3 viewPos)
{
    return mul((float3x3)g_V, viewPos - g_V[3].xyz);
}

float VolumePhase(float cosAngle)
{
    const float g = clamp(g_FogVolumeAniso, -0.95f, 0.95f);
    const float denom = max(1.0f + g * g - 2.0f * g * cosAngle, 1e-4f);

    return (1.0f - g * g) / (4.0f * 3.14159265f * denom * sqrt(denom));
}

#endif
