#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_graphics.hlsli"
#include "common/depth.hlsli"
#include "common/scenefog.hlsli"

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


float4 PSMain(PSInput input) : SV_TARGET
{
    float2 depthSize;
    g_SR8.GetDimensions(depthSize.x, depthSize.y);

    const float depth = g_SR8.Load(int3(input.Pos.xy, 0)).r;
    const float3 worldPos = WorldPosition(input.Pos.xy / depthSize, depth);

    return SceneFog(worldPos);
}
