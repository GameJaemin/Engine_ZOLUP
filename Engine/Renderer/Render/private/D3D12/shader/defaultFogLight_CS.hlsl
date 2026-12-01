#include "common/registers_compute.hlsli"

Texture2D g_ShadowGlobal : CS_READ_TEX(0);
Texture2D g_ShadowLocal  : CS_READ_TEX(1);

#include "common/attenuation.hlsli"
#include "common/shadow.hlsli"
#include "common/fog.hlsli"
#include "common/volumefog.hlsli"

RWTexture3D<float4> g_OutScatter : CS_WRITE_TEX(0);


[numthreads(8, 8, 8)]
void CSMain(uint3 id : SV_DispatchThreadID)
{
    uint3 gridSize;
    g_OutScatter.GetDimensions(gridSize.x, gridSize.y, gridSize.z);

    if (any(id >= gridSize))
        return;

    const float3 cell = ((float3)id + 0.5f) / (float3)gridSize;
    const float3 viewPos = VolumeViewPosition(cell.xy, VolumeSliceToViewZ(cell.z));
    const float3 P = VolumeWorldPosition(viewPos);

    const float density = length(viewPos) > g_FogStartDist ? FogDensityAt(P.y) : 0.0f;

    if (density <= 0.0f)
    {
        g_OutScatter[id] = 0.0f.xxxx;
        return;
    }

    const float3 toEye = normalize(g_EyePos - P);

    float3 light = g_LCol.rgb * VolumePhase(dot(normalize(g_LDir), toEye)) * GlobalShadowPreset(P, 0);

    const uint2 presetMask = PresetLightMask(0);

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

        light += l.l_Col * (l.l_VolScale * atten * VolumePhase(dot(-L, toEye)) * LocalShadow(i, P, 0, presetMask));
    }

    const float3 scatter = g_FogColor + light * g_FogVolumeAlbedo * (g_FogVolumeIntensity * 3.14159265f);

    g_OutScatter[id] = float4(scatter * density, density);
}
