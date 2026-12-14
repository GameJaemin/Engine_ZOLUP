#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer SharpenCB : ACTION_DATA_CB
{
    float act_Sharpness;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


float3 Tap(float2 uv, float2 texSize)
{
    return saturate(g_SR0.SampleLevel(g_SamplerLinearClamp, ClampToViewport(uv, texSize, 0.5f), 0).rgb);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float2 texel = 1.0f / texSize;
    const float2 uv = input.Pos.xy * texel;

    const float4 center = g_SR0.SampleLevel(g_SamplerLinearClamp, uv, 0);

    if (act_Sharpness <= 0.0f)
        return center;

    const float3 colorM = saturate(center.rgb);
    const float3 colorN = Tap(uv + float2( 0.0f, -1.0f) * texel, texSize);
    const float3 colorS = Tap(uv + float2( 0.0f,  1.0f) * texel, texSize);
    const float3 colorW = Tap(uv + float2(-1.0f,  0.0f) * texel, texSize);
    const float3 colorE = Tap(uv + float2( 1.0f,  0.0f) * texel, texSize);

    const float3 colorMin = min(colorM, min(min(colorN, colorS), min(colorW, colorE)));
    const float3 colorMax = max(colorM, max(max(colorN, colorS), max(colorW, colorE)));

    const float3 amount = sqrt(saturate(min(colorMin, 1.0f - colorMax) / max(colorMax, 0.0001f)));

    const float3 weight = amount * (-1.0f / lerp(8.0f, 5.0f, saturate(act_Sharpness)));

    const float3 color = (colorM + (colorN + colorS + colorW + colorE) * weight) / (1.0f + 4.0f * weight);

    return float4(saturate(color), center.a);
}
