#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer GlitchCB : ACTION_DATA_CB
{
    float act_BlockShift;
    float act_BlockHeight;
    float act_Wave;
    float act_WaveScale;
    float act_ColorSplit;
    float act_Scanline;
    float act_Rate;
    float act_Chance;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


static const float GLITCH_BLOCK_RATIO = 0.4f;
static const float GLITCH_SCANLINE_PERIOD = 4.0f;


float Hash(float2 p)
{
    float3 p3 = frac(float3(p.xyx) * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);

    return frac((p3.x + p3.y) * p3.z);
}

float Wave(float x, float seed)
{
    const float i = floor(x);
    const float f = x - i;

    return lerp(Hash(float2(i, seed)), Hash(float2(i + 1.0f, seed)), f) * 2.0f - 1.0f;
}

float2 GlitchTexUV(float2 viewportUV, float2 texSize)
{
    viewportUV.x = frac(viewportUV.x);

    return ClampToViewport(ViewportToTexUV(viewportUV, texSize), texSize, 0.5f);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texSize;
    g_SR0.GetDimensions(texSize.x, texSize.y);

    const float2 vuv = ViewportUV(input.Pos.xy);

    const float tick = floor(g_Time * max(act_Rate, 0.0f));

    const float gate = step(Hash(float2(tick, 7.0f)), act_Chance) * step(0.0001f, act_Chance);

    const float band = floor(vuv.y / max(act_BlockHeight, 0.001f) + Hash(float2(tick, 3.0f)));
    const float bandOn = step(1.0f - GLITCH_BLOCK_RATIO, Hash(float2(band, tick)));
    const float blockOffset = (Hash(float2(band, tick + 13.0f)) * 2.0f - 1.0f) * act_BlockShift * bandOn;

    const float waveX = vuv.y * max(act_WaveScale, 0.0f);
    const float n = Wave(waveX, tick) * 0.7f + Wave(waveX * 3.1f, tick + 31.0f) * 0.3f;
    const float waveOffset = n * abs(n) * act_Wave;

    const float offset = (blockOffset + waveOffset) * gate;
    const float split = act_ColorSplit * gate;

    const float4 center = g_SR0.SampleLevel(g_SamplerLinearClamp, GlitchTexUV(vuv + float2(offset, 0.0f), texSize), 0);

    float3 color = center.rgb;

    if (split > 0.0f)
    {
        color.r = g_SR0.SampleLevel(g_SamplerLinearClamp, GlitchTexUV(vuv + float2(offset + split, 0.0f), texSize), 0).r;
        color.b = g_SR0.SampleLevel(g_SamplerLinearClamp, GlitchTexUV(vuv + float2(offset - split, 0.0f), texSize), 0).b;
    }

    const float lineDark = step(0.5f, frac(input.Pos.y / GLITCH_SCANLINE_PERIOD));

    color *= 1.0f - saturate(act_Scanline) * lineDark;

    return float4(color, center.a);
}
