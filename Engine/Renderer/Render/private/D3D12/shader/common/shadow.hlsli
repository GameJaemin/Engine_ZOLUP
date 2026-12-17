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

int GlobalCascade(float3 P)
{
    const float viewDepth = mul(float4(P, 1.0f), g_V).z;

    int cascade = -1;

    [unroll]
    for (int i = 3; i >= 0; i--)
    {
        if (g_LSplit[i] > 0.0f && viewDepth <= g_LSplit[i])
            cascade = i;
    }

    return cascade;
}

float GlobalShadow(float3 P)
{
    const int cascade = GlobalCascade(P);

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

static const int SHADOW_SOFT_TAPS = 4;  // 탭마다 SampleCmp 하드웨어 2x2 필터가 붙어 4탭으로도 경계가 부드러움 (8 -> 4, 조명 많은 장면의 PS 비용 절감)
static const float SHADOW_SOFT_RADIUS_TEXELS = 1.5f;
static const float SHADOW_SOFT_MIN_COS = 0.25f;
static const float SHADOW_SOFT_GOLDEN_ANGLE = 2.39996323f;

float ShadowTexelWorld(float3 P, matrix lightVP, float tileScale, float atlasWidth)
{
    const float w = abs(mul(float4(P, 1.0f), lightVP).w);
    const float clipPerWorld = length(float3(lightVP[0][0], lightVP[1][0], lightVP[2][0]));

    return 2.0f * w / max(clipPerWorld * tileScale * atlasWidth, 1e-6f);
}

float GlobalShadowTexel(float3 P, uint preset)
{
    const uint index = preset * SHADOW_PRESET_ENTRY_MAX + SHADOW_PRESET_GLOBAL;

    float2 atlasSize;

    if (g_ShadowPresets[index].lightSlot != 0)
    {
        g_ShadowLocal.GetDimensions(atlasSize.x, atlasSize.y);
        return ShadowTexelWorld(P, g_ShadowPresets[index].vp, g_ShadowPresets[index].tile.x, atlasSize.x);
    }

    const int cascade = GlobalCascade(P);

    if (cascade < 0)
        return 0.0f;

    g_ShadowGlobal.GetDimensions(atlasSize.x, atlasSize.y);
    return ShadowTexelWorld(P, g_LVP[cascade], g_LTile[cascade].x, atlasSize.x);
}

float GlobalShadowPresetSoft(float3 P, float3 N, uint preset, int taps, float radiusTexels)
{
    const float radius = GlobalShadowTexel(P, preset) * radiusTexels;

    if (taps <= 1 || !(radius > 0.0f) || !any(N))
        return GlobalShadowPreset(P, preset);

    const float3 n = normalize(N);
    const float3 L = normalize(-g_LDir);
    const float NdotL = dot(n, L);

    float3 T = L - n * NdotL;
    T = dot(T, T) > 1e-6f ? normalize(T) : normalize(cross(abs(n.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f), n));
    const float3 B = cross(n, T);

    const float stretch = 1.0f / max(abs(NdotL), SHADOW_SOFT_MIN_COS);

    float sum = 0.0f;

    for (int i = 0; i < taps; i++)
    {
        const float r = sqrt(((float)i + 0.5f) / (float)taps) * radius;
        const float a = (float)i * SHADOW_SOFT_GOLDEN_ANGLE;

        sum += GlobalShadowPreset(P + (T * (cos(a) * stretch) + B * sin(a)) * r, preset);
    }

    return sum / (float)taps;
}

float GlobalShadowPresetSoft(float3 P, float3 N, uint preset)
{
    return GlobalShadowPresetSoft(P, N, preset, SHADOW_SOFT_TAPS, SHADOW_SOFT_RADIUS_TEXELS);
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

bool FindLocalShadowEntry(uint lightId, uint preset, uint2 presetMask, out uint index)
{
    index = preset * SHADOW_PRESET_ENTRY_MAX;

    const uint bits = lightId < 32 ? presetMask.x : presetMask.y;

    if (lightId >= 64 || ((bits >> (lightId & 31)) & 1) == 0)
        return false;

    [loop]
    for (uint k = 0; k < SHADOW_PRESET_LOCAL_MAX; k++)
    {
        if (g_ShadowPresets[preset * SHADOW_PRESET_ENTRY_MAX + k].lightSlot == lightId)
        {
            index = preset * SHADOW_PRESET_ENTRY_MAX + k;
            break;
        }
    }

    return true;
}

float LocalShadow(uint lightId, float3 P, uint preset, uint2 presetMask)
{
    uint index;

    if (!FindLocalShadowEntry(lightId, preset, presetMask, index))
        return 1.0f;

    return PresetShadow(index, P);
}

float LocalShadowTexel(uint index, float3 P)
{
    float2 atlasSize;
    g_ShadowLocal.GetDimensions(atlasSize.x, atlasSize.y);

    float3 pos = P;

    if (g_ShadowPresets[index].type == 1)
    {
        uint face;
        pos = PointShadowFace(P - g_Lights[min(g_ShadowPresets[index].lightSlot, 63)].l_Pos, face);
    }

    return ShadowTexelWorld(pos, g_ShadowPresets[index].vp, g_ShadowPresets[index].tile.x, atlasSize.x);
}

float LocalShadowSoft(uint lightId, float3 P, float3 N, uint preset, uint2 presetMask, int taps, float radiusTexels)
{
    uint index;

    if (!FindLocalShadowEntry(lightId, preset, presetMask, index))
        return 1.0f;

    const float radius = LocalShadowTexel(index, P) * radiusTexels;

    if (taps <= 1 || !(radius > 0.0f) || !any(N))
        return PresetShadow(index, P);

    const float3 n = normalize(N);
    const float3 toLight = g_Lights[min(lightId, 63)].l_Pos - P;
    const float3 L = dot(toLight, toLight) > 1e-8f ? normalize(toLight) : n;
    const float NdotL = dot(n, L);

    float3 T = L - n * NdotL;
    T = dot(T, T) > 1e-6f ? normalize(T) : normalize(cross(abs(n.y) < 0.99f ? float3(0.0f, 1.0f, 0.0f) : float3(1.0f, 0.0f, 0.0f), n));
    const float3 B = cross(n, T);

    const float stretch = 1.0f / max(abs(NdotL), SHADOW_SOFT_MIN_COS);

    float sum = 0.0f;

    for (int i = 0; i < taps; i++)
    {
        const float r = sqrt(((float)i + 0.5f) / (float)taps) * radius;
        const float a = (float)i * SHADOW_SOFT_GOLDEN_ANGLE;

        sum += PresetShadow(index, P + (T * (cos(a) * stretch) + B * sin(a)) * r);
    }

    return sum / (float)taps;
}

float LocalShadowSoft(uint lightId, float3 P, float3 N, uint preset, uint2 presetMask)
{
    return LocalShadowSoft(lightId, P, N, preset, presetMask, SHADOW_SOFT_TAPS, SHADOW_SOFT_RADIUS_TEXELS);
}

#endif
