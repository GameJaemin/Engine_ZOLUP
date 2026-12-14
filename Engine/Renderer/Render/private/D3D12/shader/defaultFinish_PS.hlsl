#include "common/registers_edit.hlsli"
#include "common/viewport.hlsli"

cbuffer FinishCB : ACTION_DATA_CB
{
    float act_VignetteIntensity;
    float act_VignetteRadius;
    float act_VignetteSoftness;
    float act_VignetteRound;
    float act_FadeR;
    float act_FadeG;
    float act_FadeB;
    float act_FadeAmount;
    float act_GrainIntensity;
    float act_GrainSize;
    float act_GrainFps;
    float act_DitherBits;
};

struct PSInput
{
    float4 Pos : SV_POSITION;
    float2 UV : TEXCOORD0;
};


float Hash(float2 p)
{
    float3 p3 = frac(p.xyx * 0.1031f);
    p3 += dot(p3, p3.yzx + 33.33f);

    return frac((p3.x + p3.y) * p3.z);
}

float3 ToDisplay(float3 color)
{
    color = saturate(color);

    const float3 lo = color * 12.92f;
    const float3 hi = 1.055f * pow(color, 1.0f / 2.4f) - 0.055f;

    return lerp(hi, lo, step(color, 0.0031308f));
}

float3 ToLinear(float3 color)
{
    color = saturate(color);

    const float3 lo = color / 12.92f;
    const float3 hi = pow((color + 0.055f) / 1.055f, 2.4f);

    return lerp(hi, lo, step(color, 0.04045f));
}


float3 ApplyVignette(float3 color, float2 pixel)
{
    float2 d = ViewportUV(pixel) * 2.0f - 1.0f;

    const float aspect = g_LayerViewport.z / g_LayerViewport.w;
    d.x *= lerp(1.0f, aspect, saturate(act_VignetteRound));

    const float dist = length(d);
    const float dark = smoothstep(act_VignetteRadius, act_VignetteRadius + max(act_VignetteSoftness, 0.0001f), dist);

    return color * (1.0f - saturate(act_VignetteIntensity) * dark);
}

float3 ApplyFade(float3 color)
{
    return lerp(color, float3(act_FadeR, act_FadeG, act_FadeB), saturate(act_FadeAmount));
}

float3 ApplyGrain(float3 display, float2 pixel)
{
    const float2 cell = floor(pixel / max(act_GrainSize, 1.0f));
    const float seed = floor(g_Time * act_GrainFps);

    const float grain = Hash(cell + seed * float2(17.0f, 59.0f)) - 0.5f;

    const float luma = dot(display, float3(0.2126f, 0.7152f, 0.0722f));
    const float weight = 1.0f - luma * luma;

    return display + grain * act_GrainIntensity * weight;
}

float3 ApplyDither(float3 display, float2 pixel)
{
    if (act_DitherBits < 1.0f)
        return display;

    const float jitter = Hash(pixel + 0.5f) - Hash(pixel + 113.5f);
    const float oneStep = 1.0f / (exp2(act_DitherBits) - 1.0f);

    return display + jitter * oneStep;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    const float4 scene = g_SR0.Load(int3(input.Pos.xy, 0));
    const float2 pixel = floor(input.Pos.xy);

    float3 color = scene.rgb;

    color = ApplyVignette(color, pixel + 0.5f);
    color = ApplyFade(color);

    float3 display = ToDisplay(color);

    display = ApplyGrain(display, pixel);
    display = ApplyDither(display, pixel);

    return float4(ToLinear(display), scene.a);
}
