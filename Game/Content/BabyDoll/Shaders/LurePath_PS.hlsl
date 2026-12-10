#include "common/registers_draw.hlsli"

// Wind-up lure path preview: one straight run of the predicted path.
// The quad has a one-metre half extent (cm after loading); the object scale
// sets the run's half width (x) and half length (z). Local +z is the way the
// lure walks. Draws a faint centre line with chevrons pointing forward.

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
    const float across = dot(rel, axisX / halfWidth);
    const float along = dot(rel, axisZ / halfLength) + halfLength; // 0 at the start
    const float side = abs(across) / halfWidth;                      // 0 centre, 1 edge

    // Centre line.
    const float lineHalf = 0.12f;
    const float lineFeather = max(0.02f, fwidth(side));
    const float lineMask = 1.0f - smoothstep(lineHalf - lineFeather, lineHalf + lineFeather, side);

    // Chevrons every 36cm: "^" shapes pointing along +z.
    const float spacing = 36.0f;
    const float thickness = 7.0f;
    const float v = fmod(along, spacing) + abs(across) * 0.9f;
    const float chevronFeather = max(0.75f, fwidth(v));
    const float chevron = smoothstep(spacing - thickness - chevronFeather, spacing - thickness, v)
        * (1.0f - smoothstep(spacing - chevronFeather, spacing, v));

    // Soft side and end edges.
    const float edge = 1.0f - smoothstep(0.8f, 1.0f, side);
    const float ends = smoothstep(0.0f, 6.0f, along) * smoothstep(0.0f, 6.0f, halfLength * 2.0f - along);
    const float shape = max(lineMask * 0.45f, chevron) * edge * ends;
    clip(shape - 0.001f);
    // Unlit tint, material alpha blending and normal scene depth testing.
    return float4(obj_Col.rgb, obj_Col.a * shape);
}
