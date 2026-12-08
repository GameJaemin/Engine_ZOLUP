#include "common/registers_draw.hlsli"

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float3 worldPos : TEXCOORD3;
};

float4 PSMain(PSInput input) : SV_TARGET
{
    // The quad has a one-metre half extent. The model loader converts it to cm.
    const float3 center = mul(float4(0, 0, 0, 1), obj_W).xyz;
    const float radius = length(mul(float4(100, 0, 0, 0), obj_W).xyz);
    clip(radius - 1.0f);
    const float distanceFromCenter = length(input.worldPos.xz - center.xz);
    // Keep the outer edge at the actual hearing radius. Only tiny rings narrow.
    const float width = min(12.0f, radius * 0.8f);
    const float inward = radius - distanceFromCenter;
    clip(inward);
    clip(width - inward);
    const float across = saturate(inward / width);
    const float profile = lerp(0.22f, 1.0f, pow(abs(across * 2.0f - 1.0f), 1.6f));
    const float feather = min(width * 0.2f, max(0.65f, fwidth(distanceFromCenter)));
    const float edge = smoothstep(0, feather, inward) * smoothstep(0, feather, width - inward);
    // Unlit tint, normal material alpha blending and normal scene depth testing.
    return float4(obj_Col.rgb, obj_Col.a * profile * edge);
}
