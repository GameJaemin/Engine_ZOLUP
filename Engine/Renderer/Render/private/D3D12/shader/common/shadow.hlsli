#ifndef SHADOW_HLSLI
#define SHADOW_HLSLI

#include "registers_common.hlsli"

float SampleShadowTile(Texture2D atlas, float3 P, matrix lightVP, float4 tile)
{
    const float4 posL = mul(float4(P, 1.0f), lightVP);

    if (posL.w <= 0.0f)
        return 1.0f;

    const float3 ndc = posL.xyz / posL.w;

    float2 uv = ndc.xy * float2(0.5f, -0.5f) + 0.5f;

    if (any(uv < 0.0f) || any(uv > 1.0f) || ndc.z > 1.0f)
        return 1.0f;

    float2 atlasSize;
    atlas.GetDimensions(atlasSize.x, atlasSize.y);

    const float2 halfTexel = 0.5f / atlasSize;

    uv = clamp(uv * tile.xy + tile.zw, tile.zw + halfTexel, tile.zw + tile.xy - halfTexel);

    return atlas.SampleCmpLevelZero(g_SamplerShadow, uv, ndc.z);
}

float GlobalShadow(float3 P)
{
    const float viewDepth = mul(float4(P, 1.0f), g_V).z;

    int cascade = -1;

    [unroll]
    for (int i = 3; i >= 0; i--)
    {
        if (g_LSplit[i] > 0.0f && viewDepth <= g_LSplit[i])
            cascade = i;
    }

    if (cascade < 0)
        return 1.0f;

    return SampleShadowTile(g_ShadowGlobal, P, g_LVP[cascade], g_LTile[cascade]);
}

float3 PointShadowFace(float3 d, out uint face)
{
    const float3 a = abs(d);

    if (a.x >= a.y && a.x >= a.z)
    {
        face = d.x >= 0.0f ? 0 : 1;
        return d.x >= 0.0f ? float3(-d.z, d.y, d.x) : float3(d.z, d.y, -d.x);
    }

    if (a.y >= a.z)
    {
        face = d.y >= 0.0f ? 2 : 3;
        return d.y >= 0.0f ? float3(d.x, -d.z, d.y) : float3(d.x, d.z, -d.y);
    }

    face = d.z >= 0.0f ? 4 : 5;
    return d.z >= 0.0f ? float3(d.x, d.y, d.z) : float3(-d.x, d.y, -d.z);
}

float PresetShadow(uint index, float3 P)
{
    const float4 tile = g_ShadowPresets[index].tile;

    if (tile.x <= 0.0f)
        return 1.0f;

    if (g_ShadowPresets[index].type == 1)
    {
        uint face;
        const float3 facePos = PointShadowFace(P - g_Lights[min(g_ShadowPresets[index].lightSlot, 63)].l_Pos, face);

        const uint grid = (uint)(1.0f / tile.x + 0.5f);
        const uint cell = (uint)(tile.w * grid + 0.5f) * grid + (uint)(tile.z * grid + 0.5f) + face;
        const float4 faceTile = float4(tile.xy, (float)(cell % grid) * tile.x, (float)(cell / grid) * tile.y);

        return SampleShadowTile(g_ShadowLocal, facePos, g_ShadowPresets[index].vp, faceTile);
    }

    return SampleShadowTile(g_ShadowLocal, P, g_ShadowPresets[index].vp, tile);
}

float GlobalShadowPreset(float3 P, uint preset)
{
    const uint index = preset * SHADOW_PRESET_ENTRY_MAX + SHADOW_PRESET_GLOBAL;

    if (g_ShadowPresets[index].lightSlot == 0)
        return GlobalShadow(P);

    return PresetShadow(index, P);
}

uint2 PresetLightMask(uint preset)
{
    uint2 mask = uint2(0, 0);

    [unroll]
    for (uint k = 0; k < SHADOW_PRESET_LOCAL_MAX; k++)
    {
        const uint lightId = g_ShadowPresets[preset * SHADOW_PRESET_ENTRY_MAX + k].lightSlot;

        if (lightId != 0 && lightId < 32)
            mask.x |= 1u << lightId;
        else if (lightId >= 32 && lightId < 64)
            mask.y |= 1u << (lightId - 32);
    }

    return mask;
}

float LocalShadow(uint lightId, float3 P, uint preset, uint2 presetMask)
{
    const uint bits = lightId < 32 ? presetMask.x : presetMask.y;

    if (lightId >= 64 || ((bits >> (lightId & 31)) & 1) == 0)
        return 1.0f;

    uint index = preset * SHADOW_PRESET_ENTRY_MAX;

    [loop]
    for (uint k = 0; k < SHADOW_PRESET_LOCAL_MAX; k++)
    {
        if (g_ShadowPresets[preset * SHADOW_PRESET_ENTRY_MAX + k].lightSlot == lightId)
        {
            index = preset * SHADOW_PRESET_ENTRY_MAX + k;
            break;
        }
    }

    return PresetShadow(index, P);
}

#endif
