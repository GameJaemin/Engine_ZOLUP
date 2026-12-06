#include "common/registers_edit.hlsli"
#include "common/depth.hlsli"
#include "common/viewport.hlsli"
#include "common/lighting.hlsli"

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


float3 GeometryNormal(float2 pixel, float depth, float3 P, float3 V)
{
    const int3 texel = int3(pixel, 0);

    const float left  = g_SR8.Load(texel + int3(-1, 0, 0)).r;
    const float right = g_SR8.Load(texel + int3(1, 0, 0)).r;
    const float up    = g_SR8.Load(texel + int3(0, -1, 0)).r;
    const float down  = g_SR8.Load(texel + int3(0, 1, 0)).r;

    const bool useLeft = abs(left - depth) < abs(right - depth);
    const bool useUp = abs(up - depth) < abs(down - depth);

    const float2 pixelX = pixel + float2(useLeft ? -1.0f : 1.0f, 0.0f);
    const float2 pixelY = pixel + float2(0.0f, useUp ? -1.0f : 1.0f);

    const float3 Px = WorldPosition(ViewportUV(pixelX), useLeft ? left : right);
    const float3 Py = WorldPosition(ViewportUV(pixelY), useUp ? up : down);

    const float3 Ng = cross(Px - P, Py - P);

    return dot(Ng, V) < 0.0f ? -Ng : Ng;
}


float4 PSMain(PSInput input) : SV_TARGET
{
    const int3 pixel = int3(input.Pos.xy, 0);

    const float depth = g_SR8.Load(pixel).r;

    if (depth >= 1.0f)
        discard;

    const float3 albedo = g_SR0.Load(pixel).rgb;
    const float3 N = normalize(g_SR1.Load(pixel).xyz * 2.0f - 1.0f);
    const float4 ormPreset = g_SR2.Load(pixel);
    const float3 orm = ormPreset.rgb;
    const uint shadowPreset = (uint)(ormPreset.a + 0.5f);
    const float3 emission = g_SR3.Load(pixel).rgb;

    const float3 P = WorldPosition(ViewportUV(input.Pos.xy), depth);
    const float3 V = normalize(g_EyePos - P);

    const float ao = orm.r * ScreenAO(input.Pos.xy);
    const float3 Ng = GeometryNormal(input.Pos.xy, depth, P, V);
    const float3 color = ShadeSurfaceAllLights(P, N, V, albedo, orm.g, orm.b, ao, shadowPreset, Ng) + emission;

    return float4(color, 1.0f);
}
