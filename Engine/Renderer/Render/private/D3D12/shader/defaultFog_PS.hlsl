#include "common/registers_edit.hlsli"
#include "common/depth.hlsli"
#include "common/viewport.hlsli"
#include "common/scenefog.hlsli"

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


float4 PSMain(PSInput input) : SV_TARGET
{
    const float depth = g_SR8.Load(int3(input.Pos.xy, 0)).r;
    const float3 worldPos = WorldPosition(ViewportUV(input.Pos.xy), depth);

    return SceneFog(worldPos);
}
