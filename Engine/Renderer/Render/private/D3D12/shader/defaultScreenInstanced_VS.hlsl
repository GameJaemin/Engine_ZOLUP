#define REGISTERS_NO_BUILTIN_OBJECT
#include "common/registers_draw.hlsli"
#include "common/screen.hlsli"

StructuredBuffer<ScreenInstance> g_Instances : DRAW_BUFFER(1);


struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
    float4 Color : COLOR0;
    float4 Clip : SV_ClipDistance0;
};


PSInput VSMain(float4 position : POSITION, uint instanceId : SV_InstanceID)
{
    const ScreenInstance inst = g_Instances[instanceId];

    const float2 corner = float2(position.x * 0.5f + 0.5f, 0.5f - position.y * 0.5f);

    const float2 localPx = inst.Rect.xy + corner * inst.Rect.zw;

    const float2 pivotPx = obj_Rect.xy + obj_Pivot * obj_Rect.zw;
    const float2 offset = localPx - obj_Pivot * obj_Rect.zw;

    float s, c;
    sincos(obj_Rotation, s, c);
    const float2 rotated = float2(offset.x * c - offset.y * s, offset.x * s + offset.y * c);

    const float2 posPx = pivotPx + rotated;
    const float2 ndc = posPx / g_ActionViewport.zw * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f);

    const float2 clipMin = obj_ClipRect.xy;
    const float2 clipMax = obj_ClipRect.xy + obj_ClipRect.zw;
    const bool useClip = obj_ClipRect.z > 0.0f && obj_ClipRect.w > 0.0f;

    PSInput result;
    result.Pos = float4(ndc, 0.0f, 1.0f);
    result.UV = inst.UVRect.xy + corner * inst.UVRect.zw;
    result.Color = inst.BlendColor;
    result.Clip = useClip ? float4(posPx - clipMin, clipMax - posPx) : float4(1.0f, 1.0f, 1.0f, 1.0f);

    return result;
}
