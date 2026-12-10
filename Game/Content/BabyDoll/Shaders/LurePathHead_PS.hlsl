#include "common/registers_draw.hlsli"

// Wind-up lure path preview: the arrow head at the end of the path.
// Same quad as LurePath_PS; the object scale sets the head's half width (x)
// and half length (z), and local +z is where it points.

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
    const float3 center = mul(float4(0, 0, 0, 1), obj_W).xyz;
    const float3 axisX = mul(float4(100, 0, 0, 0), obj_W).xyz;
    const float3 axisZ = mul(float4(0, 0, 100, 0), obj_W).xyz;
    const float halfWidth = length(axisX);
    const float halfLength = length(axisZ);
    clip(halfWidth - 0.5f);
    clip(halfLength - 0.5f);
    const float3 rel = input.worldPos - center;
    const float u = dot(rel, axisX / halfWidth) / halfWidth;                        // -1 .. 1
    const float w = (dot(rel, axisZ / halfLength) + halfLength) / (2.0f * halfLength); // 0 base .. 1 tip
    // Triangle: full width at the base, a point at the tip.
    const float inside = (1.0f - w) - abs(u);
    const float feather = max(0.03f, fwidth(inside));
    const float shape = smoothstep(0.0f, feather, inside) * smoothstep(0.0f, 0.06f, w);
    clip(shape - 0.001f);
    return float4(obj_Col.rgb, obj_Col.a * shape);
}
